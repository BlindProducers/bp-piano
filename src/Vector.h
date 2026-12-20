#pragma once

namespace bppiano {
#if defined(__clang__) && !defined(BP_PORTABLE_VECTOR)
using Vec = float __attribute__((ext_vector_type(4)));
#else
// Keep the same four lanes and reduction order on compilers without Clang vectors.
struct alignas(16) Vec {
    float lanes[4];
    constexpr Vec() = default;
    constexpr Vec(float a, float b, float c, float d) : lanes{a, b, c, d} {}
    constexpr Vec(float value) : Vec(value, value, value, value) {}
    float &operator[](int i) { return lanes[i]; }
    float operator[](int i) const { return lanes[i]; }
    friend Vec operator+(Vec a, Vec b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2], a[3] + b[3]}; }
    friend Vec operator-(Vec a, Vec b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2], a[3] - b[3]}; }
    friend Vec operator*(Vec a, Vec b) { return {a[0] * b[0], a[1] * b[1], a[2] * b[2], a[3] * b[3]}; }
    friend Vec operator/(Vec a, float b) { return {a[0] / b, a[1] / b, a[2] / b, a[3] / b}; }
    Vec &operator+=(Vec other) { return *this = *this + other; }
    Vec &operator*=(float scale) { return *this = *this * scale; }
};
#endif
} // namespace bppiano
