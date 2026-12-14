# aether

[![CI](https://github.com/Eowiin/aether/actions/workflows/ci.yml/badge.svg)](https://github.com/Eowiin/aether/actions/workflows/ci.yml)

A sparse-set **Entity Component System** written from scratch in C++20. It is tested on GCC, Clang and MSVC, checked with AddressSanitizer and UBSan, and benchmarked against [EnTT](https://github.com/skypjack/entt).

- **Contiguous storage**: each component type lives in a packed array, so iteration is a linear walk over memory.
- **Safe entity handles**: an entity is an index plus a generation, so a handle to a destroyed entity is detected even after its index is reused.
- **Variadic views** constrained by a C++20 concept. A view walks the smallest pool and checks the others, without a virtual call in the hot loop.
- **Const correctness enforced by the compiler**: a view on a `const Registry` only hands out `const` components, and a test checks that mutating through one fails to compile.
- **Documented exception guarantees**: `emplace` rolls back on failure, and destroying an entity never throws.

## Example

```cpp
#include "ecs/registry.hpp"

struct Position { float x, y; };
struct Velocity { float dx, dy; };

int main() {
    Registry registry;

    entity_t ship = registry.create();
    registry.emplace<Position>(ship, 0.0f, 0.0f);
    registry.emplace<Velocity>(ship, 1.0f, 0.5f);

    entity_t rock = registry.create();
    registry.emplace<Position>(rock, 10.0f, 3.0f);  // no Velocity: skipped by the view

    // Walks the smaller pool and checks the other one for each candidate
    registry.view<Position, Velocity>().each([](entity_t, Position& pos, const Velocity& vel) {
        pos.x += vel.dx;
        pos.y += vel.dy;
    });

    // A view on a const Registry only hands out const components
    const Registry& readonly = registry;
    readonly.view<Position>().each([](entity_t, const Position&) { /* ... */ });

    registry.destroy(rock);  // removes all its components; the index is recycled with a new generation
}
```

## Design

### Storage: one sparse set per component type

`ComponentPool<T>` keeps three arrays:

- `sparse`: maps an entity index to a position in the dense arrays.
- `dense_entities`: the entity stored at each position.
- `dense_components`: the components, packed with no holes.

Lookup, insertion and removal are O(1). Removal moves the last element into the hole (*swap and pop*), so the dense arrays stay packed. The cost is that removal reorders them, and this invalidation contract is documented in [`component_pool.hpp`](ecs/include/ecs/component_pool.hpp).

### Entities: index + generation

`entity_t` is a 32-bit index and a 32-bit generation. Destroying an entity frees its index for reuse, and the next entity to take that index gets the generation incremented. `contains` compares the full handle, so a stale handle never sees the new entity's components. An index whose generation reaches its maximum is retired instead of wrapping around.

### Views

`registry.view<A, B, C>()` builds a non-owning view over the pools. `each()` picks the smallest pool at runtime, walks its dense array, and checks the other pools for each candidate. The driving pool's component is read directly by dense index, the others through their sparse array.

The component list is checked at compile time: it must be non-empty, have no duplicates and contain no references or cv-qualified types.

### Error handling

Misuse that is a programming error (`get` on a missing component) is an `assert`. Recoverable errors throw (adding a component twice, using a dead entity). Operations that run during cleanup are `noexcept` and verified with `static_assert` on the component's move and destroy operations. The exception-safety paths are covered by tests that inject throwing components.

## Performance

Measured on an Apple M2 Pro with GCC 16.2 in Release (`-O3`), with EnTT 4.0.0 using views (not groups). Each figure is the median of 153 samples over 3 rounds, after warm-up, and results are cross-checked between the two libraries before timing. "Packed" means the entities sharing components are contiguous, "scattered" means they are spread randomly.

| Scenario | aether | EnTT | EnTT time ÷ aether time |
|---|---:|---:|---:|
| 2 components, 100k / 20k, 10k matching, packed | 16.4 µs | 16.5 µs | 1.00 |
| 2 components, 100k / 100k, 50k matching, packed | 89.7 µs | 84.2 µs | 0.94 |
| 2 components, 100k / 100k, 50k matching, scattered | 470.6 µs | 512.4 µs | 1.09 |
| 3 components, 100k / 50k / 20k, packed | 19.6 µs | 24.3 µs | 1.24 |
| 3 components, 100k / 50k / 80k, packed | 80.0 µs | 148.8 µs | 1.86 |
| 3 components, 100k / 50k / 80k, scattered | 294.4 µs | 408.9 µs | 1.39 |

Across the full benchmark (13 scenarios), two-component iteration ranges from 6% slower to 11% faster than EnTT's views, and the four three-component scenarios are all faster, by 1.24× to 1.86×. Building a view is slower: 10.6 ns against 3.3 ns, because each pool is looked up through a `std::unordered_map<std::type_index, …>`. Replacing it with compile-time type IDs is on the roadmap.

A second benchmark compares `View::each` with hand-written loops over the same pools. On the reference scenario, the view takes 17.4 µs against 20.4 µs for the obvious manual intersection: the abstraction costs nothing over handwritten code.

Run them yourself:

```sh
./build.sh release
./build/Release/entt_bench   # aether vs EnTT
./build/Release/view_bench   # View vs hand-written loops
```

## Testing and tooling

- **Tests**: 135 Catch2 test cases, 96 of them for the ECS, plus compile-fail tests that check that misuse is rejected at compile time.
- **CI**: GitHub Actions builds with warnings as errors and runs the tests on Linux (GCC 14, Clang 18), macOS (AppleClang) and Windows (MSVC), plus an ASan + UBSan job.
- **Sanitizers**: `./build.sh sanitize` or `-DAETHER_SANITIZE=ON`.

## Building

Requires CMake 3.20+ and a C++20 compiler. Dependencies (Catch2, EnTT, raylib) are fetched by CMake.

```sh
./build.sh            # Debug  (build.bat on Windows)
./build.sh release
./build.sh sanitize   # ASan + UBSan, without the game
ctest --test-dir build/Debug
```

On macOS, `build.sh` uses `g++-16` by default; set `CXX` to use another compiler.

| CMake option | Default | Effect |
|---|---|---|
| `AETHER_BUILD_TESTS` | `ON` | Unit and compile-fail tests |
| `AETHER_BUILD_BENCHMARKS` | `ON` | `view_bench` and `entt_bench` (fetches EnTT) |
| `AETHER_BUILD_GAME` | `ON` | The raylib sandbox (fetches raylib) |
| `AETHER_SANITIZE` | `OFF` | AddressSanitizer + UBSan (GCC/Clang) |
| `AETHER_WARNINGS_AS_ERRORS` | `ON` | `-Werror` / `/WX` |

## Repository layout

```
ecs/          the library: headers, sources and tests
bench/        View against hand-written loops
benchmarks/   aether against EnTT
game/         a small raylib sandbox used to exercise the ECS (top-down driving, fixed timestep)
```

## Status

The core is complete and tested. A first tagged release is in progress. Planned for it:

- a namespace and consistent naming
- `remove<T>` and `valid(entity)`, with `emplace` returning a reference to the new component
- range-for iteration over views
- an installable CMake package (`find_package(aether)`)

Planned after that: compile-time type IDs, empty-type (tag) components, exclusion filters, a deferred command buffer and paged sparse arrays.
