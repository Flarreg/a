#include "MathBits.hpp"
#include "Bits.hpp"

#include <cmath>
#include <math.h>

namespace lab {
namespace {

// Called through volatile pointers, so the compiler can't work the values out itself.
template <class T>
using One = T (*volatile)(T);
template <class T>
using Two = T (*volatile)(T, T);

template <class T, class F>
void row(std::string& out, char const* name, int from, int to, F value) {
    out += "math ";
    out += name;
    for (int k = from; k <= to; ++k) {
        out += ' ';
        putHex(out, bitsOf(static_cast<T>(value(k))), sizeof(T) * 2);
    }
    out += '\n';
}

}

void mathTable(std::string& out) {
    One<float> const sinF = ::sinf, cosF = ::cosf, tanF = ::tanf, atanF = ::atanf, sqrtF = ::sqrtf;
    Two<float> const atan2F = ::atan2f, powF = ::powf, fmodF = ::fmodf;
    One<double> const sinD = ::sin, cosD = ::cos, tanD = ::tan, atanD = ::atan;
    Two<double> const atan2D = ::atan2, powD = ::pow, fmodD = ::fmod;

    // One degree steps, turned into radians the way the game does it: float32 factor, float32 product.
    auto const radF = [](int k) { return static_cast<float>(k) * 0.01745329252f; };
    auto const radD = [](int k) { return k * 0.017453292519943295; };
    row<float>(out, "sinf", -360, 360, [&](int k) { return sinF(radF(k)); });
    row<float>(out, "cosf", -360, 360, [&](int k) { return cosF(radF(k)); });
    row<float>(out, "tanf", -89, 89, [&](int k) { return tanF(radF(k)); });
    row<float>(out, "atanf", -200, 200, [&](int k) { return atanF(static_cast<float>(k) * 0.05f); });
    row<double>(out, "sin", -360, 360, [&](int k) { return sinD(radD(k)); });
    row<double>(out, "cos", -360, 360, [&](int k) { return cosD(radD(k)); });
    row<double>(out, "tan", -89, 89, [&](int k) { return tanD(radD(k)); });
    row<double>(out, "atan", -200, 200, [&](int k) { return atanD(k * 0.05); });
    // atan2 of every pair (a, b) in units of 7.5, a = k / 17 - 8, b = k % 17 - 8
    row<float>(out, "atan2f", 0, 288, [&](int k) { return atan2F(static_cast<float>(k / 17 - 8) * 7.5f, static_cast<float>(k % 17 - 8) * 7.5f); });
    row<double>(out, "atan2", 0, 288, [&](int k) { return atan2D((k / 17 - 8) * 7.5, (k % 17 - 8) * 7.5); });
    // powers of the eases: base (k % 21) / 20, exponent 1 + (k / 21) / 4
    row<float>(out, "powf", 0, 356, [&](int k) { return powF(static_cast<float>(k % 21) * 0.05f, 1.f + static_cast<float>(k / 21) * 0.25f); });
    row<double>(out, "pow", 0, 356, [&](int k) { return powD((k % 21) * 0.05, 1.0 + (k / 21) * 0.25); });
    row<float>(out, "sqrtf", 0, 200, [&](int k) { return sqrtF(static_cast<float>(k) * 1.7f); });
    row<float>(out, "fmodf", -50, 50, [&](int k) { return fmodF(static_cast<float>(k) * 33.3f, 360.f); });
    row<double>(out, "fmod", -50, 50, [&](int k) { return fmodD(k * 33.3, 360.0); });
}

}
