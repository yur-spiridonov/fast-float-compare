// benchmark_epsilon.cpp
//
// Compares the cost of different equality tests for double:
//   1. fastcmp::areEqual          -- 1 ULP, difference of integer codes
//   2. fastcmp::areEqual(a,b,4)   -- threshold of 4 ULP set by the caller
//   3. relative epsilon           -- |a-b| <= 4*eps*max(|a|,|b|)
//   4. scale epsilon, nextafter   -- 4 * ulp(max(|a|,|b|)) via nextafter
//   5. scale epsilon, frexp+ldexp -- 4 * ulp(max) via frexp/ldexp
//   6. scale epsilon, ilogb+ldexp -- 4 * ulp(max) via ilogb/ldexp
//
// Each method runs over the same 1,000,000 pairs; the best of 15 runs is
// reported, in nanoseconds and in TSC ticks per comparison.
//
// Build (Visual Studio): Release x64, see README_bench.txt.
// Build (g++):  g++ -O2 -std=c++17 -o benchmark_epsilon benchmark/benchmark_epsilon.cpp

#include "../include/fast_compare.hpp"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <random>
#include <vector>

#ifdef _MSC_VER
#include <intrin.h>      // __rdtsc on MSVC
#else
#include <x86intrin.h>   // __rdtsc on GCC/Clang
#endif

static const double EPS = std::numeric_limits<double>::epsilon();

static inline bool relEps(double a, double b)
{
    return std::fabs(a - b) <= 4 * EPS * std::fmax(std::fabs(a), std::fabs(b));
}

static inline bool scaleNextafter(double a, double b)
{
    double m   = std::fmax(std::fabs(a), std::fabs(b));
    double ulp = std::nextafter(m, INFINITY) - m;
    return std::fabs(a - b) <= 4 * ulp;
}

static inline bool scaleFrexp(double a, double b)
{
    int e;
    std::frexp(std::fmax(std::fabs(a), std::fabs(b)), &e);
    return std::fabs(a - b) <= 4 * std::ldexp(EPS, e - 1);
}

static inline bool scaleIlogb(double a, double b)
{
    double m = std::fmax(std::fabs(a), std::fabs(b));
    return std::fabs(a - b) <= 4 * std::ldexp(1.0, std::ilogb(m) - 52);
}

struct Result { double ns; double ticks; };

template <class F>
static Result run(F f, const std::vector<double>& A, const std::vector<double>& B)
{
    volatile long long sink = 0;          // keeps the result "used"
    Result best{1e30, 1e30};
    for (int r = 0; r < 15; ++r) {
        long long count = 0;
        auto     t0 = std::chrono::steady_clock::now();
        uint64_t c0 = __rdtsc();
        for (size_t i = 0; i < A.size(); ++i)
            count += f(A[i], B[i]);
        uint64_t c1 = __rdtsc();
        auto     t1 = std::chrono::steady_clock::now();
        sink += count;
        double ns    = std::chrono::duration<double, std::nano>(t1 - t0).count() / A.size();
        double ticks = double(c1 - c0) / A.size();
        if (ns < best.ns) best = {ns, ticks};
    }
    return best;
}

static void report(const char* name, Result r)
{
    std::printf("%-28s %8.2f ns  %8.2f ticks\n", name, r.ns, r.ticks);
}

int main()
{
    // Pairs over a wide range of magnitudes (about 1e-30 .. 1e30), both signs.
    // Half of the pairs are adjacent values, half differ by a factor of 1.5.
    std::mt19937_64 gen(5);
    std::uniform_real_distribution<double> expo(-30.0, 30.0);
    const size_t N = 1000000;
    std::vector<double> A(N), B(N);
    for (size_t i = 0; i < N; ++i) {
        double x = std::pow(10.0, expo(gen)) * ((gen() & 1) ? 1.0 : -1.0);
        A[i] = x;
        B[i] = (gen() & 1) ? std::nextafter(x, 0.0) : x * 1.5;
    }

    std::printf("Equality tests for double, %zu pairs, best of 15 runs\n\n", N);
    report("areEqual (1 ULP, codes)",   run([](double a, double b) { return fastcmp::areEqual(a, b); }, A, B));
    report("areEqual (4 ULP, codes)",   run([](double a, double b) { return fastcmp::areEqual(a, b, 4); }, A, B));
    report("relative epsilon",          run(relEps, A, B));
    report("scale epsilon, nextafter",  run(scaleNextafter, A, B));
    report("scale epsilon, frexp+ldexp",run(scaleFrexp, A, B));
    report("scale epsilon, ilogb+ldexp",run(scaleIlogb, A, B));
    return 0;
}
