#pragma once

#if defined(_MSC_VER) && defined(_M_X64) && !defined(BP_PORTABLE_VECTOR)
#include <xmmintrin.h>
#endif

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
#if defined(_MSC_VER) && defined(_M_X64) && !defined(BP_PORTABLE_VECTOR)
    // Keep the four resonators in a packed register on x64 MSVC.
    __forceinline __m128 load() const { return _mm_load_ps(lanes); }
    static __forceinline Vec packed(__m128 x) {
        Vec v;
        _mm_store_ps(v.lanes, x);
        return v;
    }
    friend __forceinline Vec operator+(Vec a, Vec b) { return packed(_mm_add_ps(a.load(), b.load())); }
    friend __forceinline Vec operator-(Vec a, Vec b) { return packed(_mm_sub_ps(a.load(), b.load())); }
    friend __forceinline Vec operator*(Vec a, Vec b) { return packed(_mm_mul_ps(a.load(), b.load())); }
    friend __forceinline Vec operator/(Vec a, float b) { return packed(_mm_div_ps(a.load(), _mm_set1_ps(b))); }
#else
    friend Vec operator+(Vec a, Vec b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2], a[3] + b[3]}; }
    friend Vec operator-(Vec a, Vec b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2], a[3] - b[3]}; }
    friend Vec operator*(Vec a, Vec b) { return {a[0] * b[0], a[1] * b[1], a[2] * b[2], a[3] * b[3]}; }
    friend Vec operator/(Vec a, float b) { return {a[0] / b, a[1] / b, a[2] / b, a[3] / b}; }
#endif
    Vec &operator+=(Vec other) { return *this = *this + other; }
    Vec &operator*=(float scale) { return *this = *this * scale; }
};
#endif
} // namespace bppiano
