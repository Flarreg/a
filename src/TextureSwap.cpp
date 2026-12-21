#include "TextureSwap.hpp"

#include "GlSheet.hpp"
#include "SheetRules.hpp"
#include "Upscaler.hpp"

#include <Geode/Geode.hpp>

#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

using namespace geode::prelude;

namespace {
    constexpr int kMaxSizeFor4x = 2048;

    struct Sheet {
        std::string path;
        CCTexture2D* texture;
        sharp::Treatment treatment;
    };

    struct Pixels {
        std::vector<uint8_t> rgba;
        int width = 0, height = 0;
        bool premultiplied = false;
    };

    std::vector<Sheet> loadedSheets() {
        std::vector<Sheet> sheets;
        auto* textures = CCTextureCache::sharedTextureCache()->m_pTextures;
        if (!textures) return sheets;

        for (auto [key, texture] : CCDictionaryExt<std::string, CCTexture2D*>(textures)) {
            std::string path = key;
            auto const treatment = sharp::classify(path);
            if (treatment != sharp::Treatment::Skip && texture && texture->m_uName) {
                sheets.push_back({ std::move(path), texture, treatment });
            }
        }
        // The block sheet matters most, so it gets memory first.
        std::ranges::stable_partition(sheets, [](Sheet const& s) { return sharp::isMainBlockSheet(s.path); });
        return sheets;
    }

    // Reads the file again the same way the game does, so texture packs work.
    bool readOriginal(Sheet const& sheet, Pixels& out) {
        auto* image = new CCImage();
        bool ok = image->initWithImageFile(sheet.path.c_str(), CCImage::kFmtPng);
        int const w = image->getWidth(), h = image->getHeight();
        ok = ok && image->getData() && image->getBitsPerComponent() == 8 &&
            w == static_cast<int>(sheet.texture->m_uPixelsWide) &&
            h == static_cast<int>(sheet.texture->m_uPixelsHigh);
        if (ok) {
            size_t const count = static_cast<size_t>(w) * h;
            uint8_t const* data = image->getData();
            out.width = w;
            out.height = h;
            out.premultiplied = image->isPremultipliedAlpha();
            if (image->hasAlpha()) {
                out.rgba.assign(data, data + count * 4);
            }
            else {
                out.rgba.resize(count * 4);
                for (size_t i = 0; i < count; ++i) {
                    std::copy_n(data + i * 3, 3, &out.rgba[i * 4]);
                    out.rgba[i * 4 + 3] = 255;
                }
            }
        }
        image->release();
        return ok;
    }

    double extraMemoryGB(int w, int h, int scale) {
        double pixels = 0;
        for (int s = scale; s > 1; s /= 2) pixels += static_cast<double>(w) * h * s * s;
        return pixels * 4 / (1024.0 * 1024.0 * 1024.0);
    }

    bool isReducedColor(CCTexture2D* texture) {
        auto const format = texture->m_ePixelFormat;
        return format == kCCTexture2DPixelFormat_RGBA4444 || format == kCCTexture2DPixelFormat_RGB5A1 ||
            format == kCCTexture2DPixelFormat_RGB565;
    }

    bool process(Sheet const& sheet, int scale, bool showOriginal) {
        Pixels original;
        if (!readOriginal(sheet, original)) {
            log::warn("Left alone, could not re-read the file: {}", sheet.path);
            return true;
        }

        int const w = original.width, h = original.height;
        std::vector<std::vector<uint8_t>> images;  // 2x, then 4x
        for (int s = 1; s < scale; s *= 2) {
            auto const& from = images.empty() ? original.rgba : images.back();
            std::vector<uint8_t> to(from.size() * 4);
            sharp::upscale2x(from.data(), w * s, h * s, to.data(), {
                .wrapX = sharp::gl::repeatsX() || sharp::repeatsSideways(sheet.path),
                .wrapY = sharp::gl::repeatsY(),
                .premultiplied = original.premultiplied,
            });
            images.push_back(std::move(to));
        }

        std::vector<sharp::gl::Level> levels;
        for (int i = static_cast<int>(images.size()) - 1; i >= 0; --i) {
            levels.push_back({ images[i].data(), w << (i + 1), h << (i + 1) });
        }
        levels.push_back({ original.rgba.data(), w, h });

        bool const ok = sharp::gl::upload(levels, showOriginal);
        // The original is now stored in full color either way.
        sheet.texture->m_ePixelFormat = kCCTexture2DPixelFormat_RGBA8888;
        if (ok && scale > 1) sheet.texture->m_bHasMipmaps = true;
        return ok;
    }
}

void sharp::apply(Options const& options) {
    auto const started = std::chrono::steady_clock::now();
    bool const showOriginal = options.showOriginal || !options.enabled;
    int const maxSize = gl::maxSize();
    double memory = 0;
    int changed = 0, overBudget = 0;
    bool gpuRefused = false;

    for (auto const& sheet : loadedSheets()) {
        auto* texture = sheet.texture;
        int const w = texture->m_uPixelsWide, h = texture->m_uPixelsHigh;
        ccGLBindTexture2D(texture->m_uName);

        int const current = gl::currentScale(w);
        if (current > 1) {
            gl::showOriginal(current, showOriginal);
            memory += extraMemoryGB(w, h, current);
        }
        if (!options.enabled || gpuRefused) continue;
        if (!options.everything && !isMainBlockSheet(sheet.path)) continue;

        int wanted = 1;
        if (sheet.treatment == Treatment::Sharpen && !gl::isPixelArtFiltered()) {
            wanted = options.extraDetail && std::max(w, h) <= kMaxSizeFor4x ? 4 : 2;
            while (wanted > 1 && std::max(w, h) * wanted > maxSize) wanted /= 2;
        }
        if (wanted > current) {
            double const added = extraMemoryGB(w, h, wanted) - (current > 1 ? extraMemoryGB(w, h, current) : 0);
            if (memory + added > options.vramLimitGB) {
                ++overBudget;
                wanted = current;
            }
            else {
                memory += added;
            }
        }
        if (wanted <= current && !(current == 1 && isReducedColor(texture))) continue;

        bool const wasReduced = isReducedColor(texture);
        if (process(sheet, std::max(wanted, 1), showOriginal)) {
            ++changed;
            log::debug("{}: {}x{} now {}x{}", sheet.path, w, h, wanted, wasReduced ? ", color depth fixed" : "");
        }
        else {
            gpuRefused = true;
            log::error("The GPU ran out of memory on {}. The rest stay original.", sheet.path);
        }
    }

    if (changed) {
        auto const seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        log::info("Sharpened {} textures in {:.1f}s, using {:.2f} GB of extra video memory", changed, seconds, memory);
    }
    if (overBudget) {
        log::warn("{} textures stay original because of the video memory limit", overBudget);
    }
}
