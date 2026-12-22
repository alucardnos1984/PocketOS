# Native C++ module SDK: implementation plan

PocketOS's language policy makes C and C++ the languages of native apps and
games, with C++ preferred for complex games and application logic
([PRODUCT_REQUIREMENTS.md](PRODUCT_REQUIREMENTS.md#programming-languages-permanent-policy)).
**Today the module system supports C only**
([MODULE-ABI.md](MODULE-ABI.md#c-modules)).

This page plans the work needed to support C++. It was written in Phase 4.1
(2026-12-22) and **nothing in it is implemented yet**. The statements about
today's code come from reading it, with file references. The statements
about the work ahead are a plan, to be confirmed by the test module in
section 13.

## 1. Baseline: lightweight C++ without exceptions or RTTI

The first supported configuration is:

| Feature | Baseline | Why |
| --- | --- | --- |
| Classes, inheritance, virtual functions, templates, lambdas, `constexpr`, namespaces, RAII | yes | the reasons to use C++ for games; they cost nothing at run time beyond what is used |
| `new` / `delete` | yes, through the firmware's allocator | objects on the heap |
| Global objects with constructors and destructors | yes, once the loader runs them (section 5) | RAII at module scope |
| Function-local statics | yes, with exported guard functions (section 7) | the common idiom |
| Exceptions | **no** (`-fno-exceptions`) | the firmware is built without them (`# CONFIG_COMPILER_CXX_EXCEPTIONS is not set`), so there is no unwinder to export; enabling them would add unwind tables to every module and the firmware |
| RTTI (`dynamic_cast`, `typeid`) | **no** (`-fno-rtti`) | `# CONFIG_COMPILER_CXX_RTTI is not set` in the firmware; type info adds read-only data to every class with virtual functions |
| Standard library | header-only parts that need no runtime: `<array>`, `<algorithm>`, `<utility>`, `<type_traits>`, `<cstdint>`, `<cstring>` | the parts that need `libstdc++` code (containers' out-of-line helpers, `std::string`, streams, threads) come later (section 7) |

## 2. Compiling `.cpp` sources

**Today:** `project_so()` in `components/elf_loader/elf_loader.cmake`
collects sources with `file(GLOB_RECURSE … "${component_dir}/*.c")`. A
`.cpp` file in a module is silently left out.

**Work:**

- Collect `*.cpp` as well, and compile it with the C++ compiler of the same
  toolchain.
- Use the same code-generation flags as C: `AOS_MODULE_CODEGEN_FLAGS`, which
  are `-fPIC -Os -ffunction-sections -fdata-sections
  -mdisable-hardware-atomics`.
- Add a new contract variable, `AOS_MODULE_CXX_FLAGS`, defined in
  `aos_module_contract.cmake` next to the C flags. Starting value:
  `-fno-exceptions -fno-rtti -fno-use-cxa-atexit`, with the C++ standard
  fixed (for example `-std=gnu++20`).
- Link with the C++ driver only if it adds nothing at run time. The `.so`
  must still link against nothing (`-nostdlib`): no `libstdc++` or
  `libsupc++` copied into the module.
- Keep each module's objects depending on its `aos_compat.json`, as the C
  objects do.

## 3. C-compatible entry points

The firmware finds a module by C names: `aos_app_abi`, `aos_app_init` and
the descriptor of `aos_app.h`, or the watchface equivalents in
`aos_watchface.h`.

- In C++ these must be declared `extern "C"`. Otherwise their names are
  mangled and the loader does not find them.
- `aos_app.h`, `aos_hal.h` and `aos_watchface.h` already wrap their
  declarations in `extern "C"` (`#ifdef __cplusplus`).
- Other headers a module may include lack the guard: `aos_fetch.h`,
  `aos_update.h` and `aos_settings_glyphs.h`, among others. Every header in
  the module SDK needs it.
- The SDK should provide a macro for the entry block, so a C++ module cannot
  get it wrong. `check_module.py` `entry` already refuses a module without
  the C names.
- Callbacks handed to LVGL or the HAL (event handlers, timers) are C
  function pointers. Static member functions and captureless lambdas
  convert to them. Capturing lambdas do not; the SDK documentation must
  say so.

## 4. C++ symbol resolution

- **Imports from the firmware** stay C names, because the headers are
  `extern "C"`. They resolve from the symbol table exactly as for C modules.
- **Symbols inside the module** (mangled names, vtables, template
  instances) are resolved by the static linker when the `.so` is linked.
  The loader never sees them, as long as the module is linked with
  everything internal hidden. The module build already uses
  `-fvisibility` and `--gc-sections`; this must be confirmed for C++ (weak
  template instances, COMDAT groups).
- **Runtime helpers the compiler calls** are the new part, listed in
  section 7. They are mangled or `__cxa_*` names and must be in the
  firmware's table (`tools/gen_symbols.py` `EXTRA_SYMBOLS`).
- `check_module.py` `symbols` already refuses any undefined name the table
  lacks. A C++ module that needs a helper the firmware does not export is
  therefore caught at build time, not at load time.

## 5. Static constructors and destructors

**Today:** the loader relocates the module and calls its entry
(`esp_elf_request()` → `elf->entry(argc, argv)` in
`components/elf_loader/src/esp_elf.c`). Nothing reads `.init_array` or
`.fini_array`.

Worse, with `CONFIG_ELF_LOADER_BUS_ADDRESS_MIRROR` the loader copies
sections **by name**: `.text`, `.data`, `.rodata`, `.data.rel.ro` and
`.bss` (`esp_elf.c`, the `SHF_ALLOC` loop). An `.init_array` section
(`SHT_INIT_ARRAY`) would not be loaded at all. Its `R_XTENSA_RELATIVE`
relocations would point outside every mapped section.

**Work, in two steps:**

1. **Refuse first, before any C++ module is built.**
   - `check_module.py` refuses a module with `.init_array`, `.fini_array`,
     `.ctors` or `.dtors` (a new check, `ctors`).
   - The loader refuses one too, with a clear error. Today it would ignore
     those sections.
   - Global objects must then be constant-initialised (`constexpr` or
     `constinit`). That is a reasonable first rule for embedded code.
2. **Support them.**
   - Load `.init_array` and `.fini_array` as data and relocate their
     entries like any pointer.
   - After relocation and before the entry, call each `.init_array` entry
     in order.
   - At unload, before freeing, call `.fini_array` in reverse order. With
     `-fno-use-cxa-atexit`, static destructors are registered there instead
     of through `__cxa_atexit`.
   - Bump `AOS_LOADER_CONTRACT_REVISION`.

## 6. Safe initialisation and unloading

- Constructors run inside `dlopen()`, before the compatibility gate's caller
  sees the handle. They must not call LVGL or start tasks. That rule
  belongs in the SDK documentation, and the test module checks it.
- Unloading today goes through `aos_dynapp_unload()` → `dlclose()`. The
  firmware only unloads a module when no live app still uses it
  (`aos_dynapp.c`, the reference count added in AmoledOS).
  - Destructors must run before the memory is freed, and only once.
  - They must not touch LVGL objects, which the runtime may already have
    deleted (`aos_dynapp.c`: "the runtime deletes the LVGL objects after…").
- A module must stop its own tasks, timers and callbacks before it is
  unloaded, as for C modules. C++ adds nothing here, except that
  destructors are a natural place for it.

## 7. Allocation and runtime support functions

The firmware already links some C++ runtime code from ESP-IDF; `nm` of
`amoledos.elf` shows these defined:

- `operator new(unsigned)`, `operator new[](unsigned)` and the `nothrow`
  form;
- `operator delete(void*)`, `operator delete(void*, unsigned)` and
  `operator delete[](void*)`;
- `std::terminate()` and `__cxa_begin_catch`.

None of them is exported to modules today. `__cxa_guard_*`,
`__cxa_pure_virtual` and `__cxa_atexit` are not linked at all.

Proposed exports, in mangled form for the symbol table:

| Need | Symbols | Notes |
| --- | --- | --- |
| `new` / `delete` | `_Znwj`, `_Znaj`, `_ZnwjRKSt9nothrow_t`, `_ZnajRKSt9nothrow_t`, `_ZdlPv`, `_ZdlPvj`, `_ZdaPv`, `_ZdaPvj` | they use `malloc`, so with `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=1024` objects over 1 KB land in PSRAM. Without exceptions, a failed plain `new` is expected to abort; the SDK should steer modules to the `nothrow` form or their own pools. To verify |
| Pure virtual call trap | `__cxa_pure_virtual` | must exist for any abstract class; can log and abort |
| Thread-safe local statics | `__cxa_guard_acquire`, `__cxa_guard_release`, `__cxa_guard_abort` | ESP-IDF's `cxx` component implements them on FreeRTOS. The alternative is `-fno-threadsafe-statics` plus a documented rule |
| Static destructors | none with `-fno-use-cxa-atexit` (section 5) | otherwise `__cxa_atexit` and a per-module `__dso_handle` |
| Library helpers (later) | `std::__throw_bad_alloc`, `std::__throw_length_error`, … | referenced by `std::vector` and others even with `-fno-exceptions`; export them, or provide SDK replacements that log and abort |

Each export is a new line in `aos_symbols.c`. That changes the build
compatibility identifier (section 10).

## 8. Supported relocations

These do not change. Code still uses `RELATIVE`, `RTLD`, `GLOB_DAT` and
`JMP_SLOT` (`components/elf_loader/src/arch/esp_elf_xtensa.c`).

- Vtables and the `.init_array` entries are pointer tables. They are
  relocated with `RELATIVE` (internal targets) or `GLOB_DAT` (firmware
  targets). Vtables go in `.data.rel.ro`, which the loader already handles.
- `check_module.py` `relocs` refuses anything else. If a C++ construct
  produced another relocation type, the build would fail, not the board.

## 9. Exceptions and RTTI policy

**Off in the SDK baseline. Enabling either is a firmware decision, not a
module decision.**

- **Exceptions** need the firmware built with
  `CONFIG_COMPILER_CXX_EXCEPTIONS`, an exported unwinder and personality
  routine, and `.eh_frame` / `.gcc_except_table` loaded and registered per
  module. They also need a memory reserve for the emergency exception pool.
  Not planned.
- **RTTI** needs `typeinfo` objects and `__dynamic_cast` exported and kept
  consistent across modules. Not planned. Games can use explicit type tags.
- A module built with either feature must be refused by the build. The
  contract flags fix `-fno-exceptions -fno-rtti`, and `check_module.py` can
  refuse `.eh_frame`, `.gcc_except_table` and `_ZTI`/`_ZTS` symbols.

## 10. Compatibility identifier changes

Each of these is an input of `tools/compat_id.py`, so each changes the
identifier and forces a rebuild of all 115 modules:

| Change | Input affected |
| --- | --- |
| New exports (`operator new`, `__cxa_*`) | symbol contract hash and count |
| `AOS_MODULE_CXX_FLAGS` | a new input, added to `compat_id.py` next to the code-generation flags; also the `-std` level |
| `.init_array` / `.fini_array` support, or the refusal | `AOS_LOADER_CONTRACT_REVISION` |

**Recommendation:** land all three together, in one contract change and one
full rebuild (about 3.25 h for the current 115 modules). Do not land them
one per release.

## 11. Memory and performance impact

The estimates below come from reading the build configuration. They are
measured in Phase 4.2 or later, not here.

- **Code placement.** Module `.text` runs from PSRAM through the MMU
  (`CONFIG_ELF_LOADER_TEXT_PSRAM_MMU`). It is fetched through the 16 KB
  instruction cache (`CONFIG_ESP32S3_INSTRUCTION_CACHE_16KB`).
  - Template instantiation and inlining enlarge `.text`, and larger code
    misses the cache more.
  - `-Os`, `--gc-sections`, and avoiding needless template variety are the
    mitigation.
  - C++ modules use no internal IRAM at all, like C modules
    ([PHASE4-HARDWARE-REPORT.md](PHASE4-HARDWARE-REPORT.md), IRAM).
- **Vtables** live in `.data.rel.ro` in PSRAM. A virtual call is one extra
  load from PSRAM, through the 32 KB data cache. That is negligible for game
  logic, and should be avoided in per-pixel loops.
- **Heap.** `new` uses the same heap as `malloc`. Internal RAM stays scarce:
  objects over 1 KB go to PSRAM, and small objects use internal RAM until
  the always-internal limit is reached. Games should allocate up front and
  pool, as the C games already do.
- **Load time.** Constructors run at `dlopen()`; they should stay trivial.
- **No new firmware IRAM.** The proposed runtime exports are small and run
  from flash. The guard functions use FreeRTOS primitives, which are already
  in IRAM.

## 12. Order of work

1. Contract and build:
   - `AOS_MODULE_CXX_FLAGS`;
   - `.cpp` in `project_so()`;
   - `extern "C"` guards in every SDK header;
   - an SDK entry macro.
2. `check_module.py`:
   - `ctors` (refuse until supported);
   - `cxxrt` (refuse exceptions and RTTI artefacts).
3. Runtime exports (section 7) through `gen_symbols.py`.
4. Loader: `.init_array` and `.fini_array` (section 5) and the
   loader-revision bump.
5. The minimal C++ test module (section 13).
6. Then the full rebuild:
   - regenerate the symbol table;
   - rebuild the firmware;
   - rebuild all modules;
   - run the QEMU identifier test;
   - run the unit tests.
7. Hardware acceptance (section 14), after the board port can load modules.

## 13. Minimal C++ test application

`tools/so_tests/cxx_basic`, built with `-IncludeTests` like `globtest`:

- An `extern "C"` entry and descriptor, made with the SDK macro.
- A class hierarchy with a virtual function and a pure virtual base, called
  through a base pointer.
- A global object whose constructor and destructor increment counters the
  firmware can read through a test hook.
- A function-local static, hit from two FreeRTOS tasks.
- `new` / `delete`, `new[]` / `delete[]`, and `new (std::nothrow)` for a
  size that cannot be satisfied (which must return `nullptr`).
- Placement `new`, `std::array`, `std::sort` and a captureless lambda handed
  to LVGL as an event callback.
- Static checks it must pass:
  - every `check_module.py` check, plus the new `ctors` and `cxxrt` checks;
  - imported symbols only from the table;
  - only the four relocation types;
  - no `.eh_frame`.

## 14. Hardware acceptance tests

On the 1.91-M, after Phase 4.2 can load modules:

1. **Load and unload `cxx_basic` 100 times.**
   - Constructor and destructor counters must match.
   - Internal and PSRAM free heap must return to the same value.
   - Executable-memory and MMU page counts must return to the same value.
2. **The local static, hit from two tasks at once**, runs its initialiser
   exactly once.
3. **A failed `nothrow` allocation** returns `nullptr`, with no abort. The
   behaviour of a failed plain `new` is recorded.
4. **A pure virtual call** in a deliberately broken build traps with a clear
   log line.
5. **Timing.** Load time and frame time of a C++ port of an existing small C
   game are compared with the C version. Acceptance: within 10 % of frame
   time, and an extra `.text` size recorded in the report.
6. **Every existing C module still loads** after the contract change: the
   full matrix, then spot checks on the board.
