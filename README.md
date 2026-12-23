# fast-float-compare

A header-only C++ library: a branchless alternative to epsilon-based floating-point equality comparison, based on the ordered-integer property of the IEEE 754 bit layout.

## The idea

In IEEE 754, a `double` or `float` is laid out in memory as `[sign | exponent | mantissa]`: for `double`, 1 sign bit, 11 exponent bits and 52 mantissa bits, packed into the same 64 bits that form a 64-bit integer, which we will call the code of the number. This means the *same* 64 bits in memory can be read either as a `double` or as an `int64_t`. Reading the same bits as another type without changing them is sometimes called **type punning** (bit reinterpretation). In C++ this is done safely with `std::memcpy`:

```cpp
double a = 1.0;
int64_t bits1;
std::memcpy(&bits1, &a, sizeof(double));  // bits1 now holds the same 64 bits as a,
                                            // just read as a signed integer
```

`bits1` is simply the name this document uses for “the bits of `a`, read as `int64_t`”. Likewise, `bits2` is the bits of a second value `b`. For example, for `a = 1.0` we get `bits1 = 4607182418800017408`. If `b = 1.0000000000000002` (the next representable `double` after `1.0`), then `bits2 = 4607182418800017409`, exactly one more. This is not a coincidence: it is the key property the library is built on.

**For two numbers of the same sign**, `bits1` and `bits2` increase and decrease together with the magnitude of the numbers, one-for-one. So `|bits1 - bits2|` is the difference of the codes of `a` and `b`. For example, if two other representable values lie between them, the difference of the codes is 3. A **grid step** is the distance between adjacent representable values. For adjacent values of the same scale, K differs by **1 ULP<sub>K</sub>**: one unit in the last place of the integer coefficient K, and in the code of the number, one unit of its lowest bit. The index K distinguishes this notion from the classical ulp(x), which is determined by the magnitude of the number (see the next section). Within one scale, a difference of N ULP<sub>K</sub> corresponds to a distance of N·β^q. For two *adjacent representable values*, as in the `1.0` example, `bits1` and `bits2` differ by exactly **1**.

Two numbers of **opposite sign are never equal**, including `+0.0` and `-0.0`: a positive number is always greater than a negative one. So the algorithm compares the signs first, and compares the codes only for numbers of the same sign. The absolute value of the difference of their codes equals the difference of the codes of their magnitudes.

Putting this together:

```cpp
bool areEqual(double a, double b) noexcept
{
    int64_t bits1, bits2;
    std::memcpy(&bits1, &a, sizeof(double));
    std::memcpy(&bits2, &b, sizeof(double));

    bool neg1 = bits1 < 0;
    bool neg2 = bits2 < 0;
    if (neg1 != neg2) return false;  // different signs: never equal

    int64_t diff = bits1 - bits2;
    if (diff < 0) diff = -diff;
    return diff <= 1;
}
```

## The classical ulp(x) and ULP<sub>K</sub>

|  | Classical ulp(x) | ULP<sub>K</sub> |
| --- | --- | --- |
| What it is | weight of the last place 2^(E−p+1), where E is the exponent of the leading 1 of the normalized number, i.e. it is set by the magnitude of the number | unit of the last place of the coefficient K in the notation \|x\| = K · 2ᵉ; its weight 2ᵉ is set by the notation, not by the magnitude of the number |
| Defined for | any real x, including non-representable ones (e.g. the exact decimal 0.1) | only for a number stored in the register |
| Used for | measuring the error of a binary number relative to the true value: \|fl(x) − x\| in ulps | comparing two binary numbers by the difference of their codes |
| Needs the true value | yes | no |

Other libraries also compare numbers by the difference of their codes. For example, `EXPECT_DOUBLE_EQ` in GoogleTest treats numbers as equal if their codes differ by at most 4. But the threshold 4 there is derived not from the format but from an estimate of computation error. One operation errs by at most 0.5 ulp relative to the true result, and 4 ulp is taken with a margin for several operations (the comment on the constant `kMaxUlps` in the GoogleTest source code). The 1 ULP<sub>K</sub> threshold in `areEqual` follows from the format itself: when the codes differ by at most 1, the rounding intervals of the two numbers coincide or touch.

Why these two views differ (normalization ties the scale to the magnitude of the number) is explained in more detail in [Epselon-and-ulp](https://github.com/yur-spiridonov/Epselon-and-ulp).

## Why 1 ULP<sub>K</sub>

If nothing is known about how two numbers were obtained, the only objective information is the difference of their codes. Adjacent values (difference of codes 1) are the two closest distinct numbers the format can represent. The 1 ULP<sub>K</sub> threshold means: if the difference of the codes does not exceed 1, the numbers are equal, otherwise they are different. This criterion relies only on the format itself, not on assumptions about the history of the numbers.

The function itself knows nothing about the history of the numbers. Any other threshold comes from external considerations, for example from a preliminary (or assumed) estimate of the computation error, and is set by the third parameter `areEqual(a, b, max_ulps)`: it is a parameter of the call, not part of the algorithm. For results of long computations or of subtracting nearly equal numbers, the actual error can be many ULP<sub>K</sub>. For example, in `double` the difference `1.1 - 1.0` differs from `0.1` by 6 ULP<sub>K</sub>, and `100.1 - 100.0` by 410 ULP<sub>K</sub>, although the exact decimal values are equal.

Like relative comparison `fabs(a-b) <= eps * max(|a|,|b|)`, comparison by codes needs no epsilon chosen for the magnitude of the numbers: the integer representation already contains the exponent.

## Where the methods diverge

The table compares four methods: `areEqual`, relative comparison |a−b| ≤ ε·max(|a|,|b|), `math.isclose` and `numpy.isclose` (the last two with their default parameters). The “Difference of codes” column is the difference of the integer codes of the two numbers.

| Pair | Difference of codes | `areEqual` (1 ULP<sub>K</sub>) | Rel. comparison | `math.isclose` | `numpy.isclose` |
| --- | --- | --- | --- | --- | --- |
| 1.0 and prev(prev(1.0)) | 2 | not equal | **equal** | **equal** | **equal** |
| 1024 and prev(prev(1024)) | 2 | not equal | **equal** | **equal** | **equal** |
| 3·dmin and 2·dmin (adjacent subnormals) | 1 | equal | **not equal** | **not equal** | equal |
| 0 and dmin | 1 | equal | **not equal** | **not equal** | equal |
| +0 and −0 | different signs | not equal | **equal** | **equal** | **equal** |
| 1e-20 and 2e-20 | 2⁵² | not equal | not equal | not equal | **equal** |
| 1e300 and 1.000001e300 | 6 724 873 095 | not equal | not equal | not equal | **equal** |
| 1.0 and 1.0 + 1e-10 | 450 360 | not equal | not equal | **equal** | **equal** |

dmin is the smallest positive `double`, ≈ 4.9·10⁻³²⁴.

- **Scale boundary** (rows “1.0 and prev(prev(1.0))” and “1024 and prev(prev(1024))”). Below a power of two the grid step is half as large. The threshold of relative comparison ε·max(|a|,|b|) = ε·2ᴱ equals the step above the boundary, which is two steps below it. So relative comparison answers “equal” for numbers whose difference of codes is 2. `math.isclose` and `numpy.isclose` also answer “equal”, because their thresholds are even larger. `areEqual` answers “not equal”.
- **Subnormal numbers** (rows “3·dmin and 2·dmin” and “0 and dmin”). The threshold of relative comparison ε·max(|a|,|b|) is smaller than dmin and rounds to 0. Then the condition |a−b| ≤ 0 holds only for identical numbers, and relative comparison answers “not equal” for numbers whose difference of codes is 1. `math.isclose` answers “not equal” for the same reason. `numpy.isclose` answers “equal” thanks to its absolute tolerance atol. `areEqual` answers “equal”.
- **±0** (row “+0 and −0”). Relative comparison, `math.isclose` and `numpy.isclose` answer “equal”. `areEqual` answers “not equal”, because the signs differ (see “The idea”).
- **Default thresholds** (rows “1e-20 and 2e-20”, “1e300 and 1.000001e300”, “1.0 and 1.0 + 1e-10”). `numpy.isclose` with atol = 1e-8 answers “equal” for any numbers below 10⁻⁸, for example for 1e-20 and 2e-20, whose difference of codes is 2⁵². `numpy.isclose` with rtol = 1e-5 answers “equal” for 1e300 and 1.000001e300, whose difference of codes is 6 724 873 095. `math.isclose` with rel_tol = 1e-9 answers “equal” for 1.0 and 1.0 + 1e-10, whose difference of codes is 450 360. These are tolerances from external considerations built into the functions.

In these places `areEqual` answers the same way at any scale: grid points next to each other mean the numbers are equal. A larger threshold is set explicitly by the third parameter.

## Usage

Header-only: just copy `include/fast_compare.hpp` into your project.

```cpp
#include "fast_compare.hpp"

double sum = 0.1 + 0.2;
double ref = 0.3;

fastcmp::areEqual(sum, ref);   // true (differ by at most 1 ULP_K: adjacent representable values)
fastcmp::areEqual(1.0, -1.0);  // false (different signs)
fastcmp::areEqual(+0.0, -0.0); // false (different signs, no exception for zero)
```

```cpp
fastcmp::areEqual(1.1 - 1.0, 0.1);         // false: 6 ULP_K
fastcmp::areEqual(1.1 - 1.0, 0.1, 6);      // true: threshold of 6 ULP_K set by the programmer
fastcmp::areEqual(1.0, -1.0, UINT64_MAX);  // false: different signs at any threshold
```

The third parameter `max_ulps` (`uint64_t` for `double`, `uint32_t` for `float`, default 1) is the largest admissible difference of the integer codes of the numbers. The numbers are equal if the difference of their codes does not exceed `max_ulps`. For numbers of the same scale it is measured in ULP<sub>K</sub>. `0` means the compared numbers are exactly equal. The threshold applies only to numbers of the same sign: numbers of different signs, including `+0.0` and `-0.0`, are unequal at any threshold.

**Precondition**: neither argument is NaN. `areEqual` does not check for NaN at runtime: the programmer must make sure the inputs are valid numbers. This is consistent with the library’s focus on the comparison itself rather than input validation.

## Correctness

Verified by the tests in [`tests/test_compare.cpp`](https://github.com/yur-spiridonov/fast-float-compare/blob/main/tests/test_compare.cpp) on:

- numbers of vastly different magnitude (from `1e-311` to `1e300`).
- positive and negative operands.
- `+0.0` / `-0.0`.
- subnormal numbers.
- `float` and `double`.
- the classic `0.1 + 0.2 != 0.3` case.

## Building the tests

`tests/test_compare.cpp` includes the header via a relative path:

```cpp
#include "../include/fast_compare.hpp"
```

Build and run the tests:

```bash
# From the fast-float-compare/ folder (repository root):
g++ -O2 -std=c++17 -o test_compare tests/test_compare.cpp
./test_compare
```

**If you copied only the `.cpp` and `.hpp` files into one folder** (for example, into an existing IDE project or a new folder without the `include/`/`tests/` structure), the `../include/` path will not resolve. Then either:

- recreate the `include/` + `tests/` folder structure, or
- change the first `#include` line in your copy of `test_compare.cpp` to `#include "fast_compare.hpp"` and put `fast_compare.hpp` in the same folder as `test_compare.cpp`.

The same applies to `benchmark/benchmark_epsilon.cpp`, which includes the header the same way (`#include "../include/fast_compare.hpp"`).

## Performance

Measured with `benchmark/benchmark_epsilon.cpp`: the same million pairs of `double` with magnitudes from about 10⁻³⁰ to 10³⁰, both signs (half of the pairs adjacent values, half differing by a factor of 1.5); best of 15 runs. Intel Core i5-11320H, MSVC, Release x64.

| Method | ns per comparison | Relative to `areEqual` |
| --- | --- | --- |
| `areEqual` (1 ULP<sub>K</sub>, difference of codes) | 1.16 | 1.0 |
| `areEqual(a, b, 4)` (threshold 4 ULP<sub>K</sub>) | 1.16 | 1.0 |
| relative comparison | 6.68 | 5.8 |
| epsilon from the scale of the number, `nextafter` | 10.70 | 9.2 |
| epsilon from the scale of the number, `ilogb` + `ldexp` | 11.95 | 10.3 |
| epsilon from the scale of the number, `frexp` + `ldexp` | 13.25 | 11.4 |

Computing an epsilon for the scale of the numbers is extra work both for the programmer, who must choose it, and for the processor: most of the time goes to the library functions that extract the exponent.

`areEqual` has two advantages over relative comparison. The first is speed: according to the table above it is 5.8 times faster (1.16 ns versus 6.68 ns). The second is that its default threshold of 1 ULP<sub>K</sub> follows from the format itself (see “Why 1 ULP<sub>K</sub>”), so it does not have to be chosen. For relative comparison the programmer must choose the threshold, and that choice is itself a source of errors. Too small a threshold gives false “not equal” because of rounding noise. Too large a threshold silently accepts larger errors than intended.

Run the benchmark yourself:

```bash
g++ -O2 -std=c++17 -o benchmark_epsilon benchmark/benchmark_epsilon.cpp
./benchmark_epsilon
```

## License

MIT, see [LICENSE](https://github.com/yur-spiridonov/fast-float-compare/blob/main/LICENSE).

## Author

Iouri Spiridonov
