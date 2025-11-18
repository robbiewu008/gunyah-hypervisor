# CLAUDE.md - Gunyah Hypervisor Development Guide for AI Assistants

This document provides comprehensive guidance for AI assistants working with the Gunyah Hypervisor codebase.

## Table of Contents

1. [Project Overview](#project-overview)
2. [Codebase Structure](#codebase-structure)
3. [Build System](#build-system)
4. [Development Workflow](#development-workflow)
5. [Code Organization](#code-organization)
6. [Custom DSL System](#custom-dsl-system)
7. [File Types and Conventions](#file-types-and-conventions)
8. [Architecture and Platform Support](#architecture-and-platform-support)
9. [Testing](#testing)
10. [Common Development Tasks](#common-development-tasks)
11. [Important Rules and Conventions](#important-rules-and-conventions)

---

## Project Overview

**Gunyah Hypervisor** is a Type-1 hypervisor designed for demanding battery-powered, real-time, safety, and security use cases. Developed by Qualcomm in Sydney, Australia.

### Key Characteristics
- **Type-1 Hypervisor**: Runs independently of any high-level OS kernel at EL2 (ARM privilege level)
- **Microkernel-inspired**: Minimal critical services, delegates non-critical services to less-privileged processes
- **Architecture**: ARM64 (ARMv8+) using AArch64 EL2 in VHE mode
- **License**: BSD 3-Clause
- **Highly Modular**: 165 modules with clear interface definitions
- **Code Generation**: Extensive use of custom DSLs for types, events, and hypercalls

### Related Repositories
The complete Gunyah system requires three repositories:
1. **gunyah-hypervisor** (this repo) - Core Type-1 hypervisor
2. **gunyah-resource-manager** - Privileged root VM for VM lifecycle and resource management
3. **gunyah-c-runtime** - Musl libc-based C runtime for OS-less application VMs
4. **gunyah-support-scripts** - Docker setup and build tools

All three main components must be built separately and packaged into a single `hypvm.elf` boot image.

---

## Codebase Structure

### Top-Level Directory Layout

```
gunyah-hypervisor/
├── hyp/                    # Core hypervisor source code (194 .c, 145 .h, 151 .tc, 128 .ev, 20 .hvc)
├── config/                 # Build configuration files
├── tools/                  # Build tools and code generators
├── docs/                   # Documentation
├── .github/                # GitHub workflows and CI
├── configure.py            # Build configuration script (820 lines)
├── SConstruct              # SCons entry point
├── .clang-format           # LLVM 12+ clang-format configuration
├── .editorconfig           # Editor configuration
└── .githooks/              # Pre-commit and commit-msg hooks

```

### hyp/ Directory Structure (Core Hypervisor)

```
hyp/
├── arch/                   # Architecture-specific code (9 variants)
│   ├── aarch64/           # AArch64 base architecture
│   ├── armv8/             # ARMv8 features
│   ├── cortex-a-v8_0/     # Cortex-A ARMv8.0
│   ├── cortex-a-v8_2/     # Cortex-A ARMv8.2
│   ├── cortex-a-v9/       # Cortex-A ARMv9
│   ├── cortex-a53/        # Cortex-A53 specific
│   └── generic/           # Generic fallbacks
├── core/                   # Core modules (35 modules)
│   ├── api/               # Hypercall API implementation
│   ├── base/              # Basic types and system registers
│   ├── boot/              # Boot and initialization
│   ├── scheduler_fprr/    # Fixed Priority Round Robin scheduler
│   ├── thread_standard/   # Thread implementation
│   ├── object_standard/   # Object management
│   ├── irq/               # Interrupt handling
│   └── ...
├── interfaces/             # Module interface definitions (62 interfaces)
├── mem/                    # Memory management (11 modules)
│   ├── addrspace/         # Virtual address space management
│   ├── memdb/             # Memory database (ownership tracking)
│   ├── pgtable/           # Page table management
│   └── ...
├── platform/               # Platform-specific code (15 modules)
│   ├── gicv3/             # ARM GICv3 interrupt controller
│   ├── arm_arch_timer/    # ARM architected timer
│   ├── psci_smc/          # PSCI implementation
│   ├── soc_qemu/          # QEMU platform support
│   └── ...
├── vm/                     # Virtual machine support (25 modules)
│   ├── vcpu/              # Virtual CPU management
│   ├── vgic/              # Virtual GIC
│   ├── virtio_mmio/       # VirtIO device support
│   ├── rootvm/            # Root VM (Resource Manager) support
│   └── ...
├── ipc/                    # Inter-VM communication
├── misc/                   # Miscellaneous modules (13 modules)
└── debug/                  # Debugging support
```

### config/ Directory Structure

```
config/
├── arch/                   # Architecture configurations (.conf)
├── featureset/             # Feature set configurations
│   ├── gunyah-rm-qemu.conf    # Standard QEMU + Resource Manager
│   └── unittests-qemu.conf    # Unit tests configuration
├── platform/               # Platform configurations
│   └── qemu.conf          # QEMU virt machine settings
├── quality/                # Build quality configurations
│   ├── debug.conf         # Debug build (-O1 -g, assertions)
│   ├── production.conf    # Production build (optimized)
│   └── production-unchecked.conf
└── include/                # Optional config includes
```

### tools/ Directory Structure

```
tools/
├── build/                  # Main build system
│   └── __main__.py        # Build script (1300+ lines)
├── codegen/                # Code generation utilities
├── events/                 # Event system parser and generator
│   ├── event_gen.py       # .ev file processor
│   └── templates/         # Cheetah3 templates
├── typed/                  # Type system parser and generator
│   ├── type_gen.py        # .tc file processor
│   ├── ir.py              # Intermediate representation (2600+ lines)
│   └── templates/         # Code generation templates
├── hypercalls/             # Hypercall generator
│   └── hypercall_gen.py   # .hvc file processor
├── grammars/               # Lark parser grammars
│   ├── typed_dsl.lark     # Type definition language
│   ├── events_dsl.lark    # Event definition language
│   └── hypercalls_dsl.lark
├── elf/                    # ELF packaging tools
│   └── package_apps.py    # Creates hypvm.elf boot image
├── vim/                    # Vim syntax files for .tc/.ev
└── debug/                  # Debugging utilities
```

---

## Build System

### Build Tools
Gunyah supports **dual build systems**:
- **Ninja** (recommended) - Fast, efficient, better incremental builds
- **SCons** - Alternative build system

### Build Configuration Parameters

Three required parameters define a build variant:
1. **platform** - Target hardware (e.g., `qemu`)
2. **featureset** - Hypervisor architecture configuration (e.g., `gunyah-rm-qemu`)
3. **quality** - Build quality (e.g., `debug`, `production`, `production-unchecked`)

### Building with Ninja (Recommended)

```bash
# Activate Python virtual environment first
. gunyah-venv/bin/activate

# Configure (run once)
./configure.py platform=qemu featureset=gunyah-rm-qemu quality=production

# Build
ninja

# Build all configurations for QEMU
./configure.py platform=qemu all=true
ninja

# Clean
ninja -t clean
```

### Building with SCons

```bash
# Configuration parameters must be specified every time
scons platform=qemu featureset=gunyah-rm-qemu quality=debug

# Build all feature sets in debug
scons platform=qemu featureset=all quality=debug

# Clean
scons -c all=true
```

### Build Output Structure

```
build/
└── <platform>/
    └── <featureset>/
        └── <quality>/
            ├── hyp.elf              # Hypervisor ELF binary
            ├── hyp.elf.map          # Linker map
            ├── gen/                 # Generated code from .tc/.ev/.hvc
            └── obj/                 # Object files
```

### Module Build Configuration

Each module has a `build.conf` file with directives:

```
# Interface declaration
interface <name>

# Module inclusion
module <path>
arch_module <arch> <path>

# Source files
source <files.c>
arch_source <arch> <files.c>

# DSL files
types <file.tc>        # Type definitions
events <file.ev>       # Event definitions
hypercalls <file.hvc>  # Hypercall definitions

# Dependencies
base_module <path>

# Include paths
local_include
```

### Creating Boot Image

The hypervisor, resource manager, and C runtime must be packaged together:

```bash
# Strip binaries
$LLVM/bin/llvm-strip -o resource-manager.strip resource-manager
$LLVM/bin/llvm-strip -o runtime.strip runtime

# Package into hypvm.elf
tools/elf/package_apps.py \
  -a resource-manager.strip \
  -r runtime.strip \
  build/qemu/gunyah-rm-qemu/production/hyp.elf \
  -o hypvm.elf
```

---

## Development Workflow

### Setting Up Development Environment

1. **Install dependencies**:
   - LLVM v15 toolchain (cross-compiled for AArch64 with musl)
   - Python 3 + virtual environment
   - Ninja or SCons
   - QEMU v7.2+ (for testing)

2. **Set environment variables**:
   ```bash
   export LLVM=/path/to/llvm15/
   export LOCAL_SYSROOT=/path/to/sysroot/  # If needed
   ```

3. **Create Python virtual environment**:
   ```bash
   python3 -m venv gunyah-venv
   . gunyah-venv/bin/activate
   pip install -r tools/requirements.txt
   ```

4. **Install git hooks** (IMPORTANT):
   ```bash
   ln -s $(realpath -s .githooks/pre-commit) .git/hooks/pre-commit
   ln -s $(realpath -s .githooks/commit-msg) .git/hooks/commit-msg
   ```

### Development Branch Strategy

- **Main branch**: `develop` (not `main` or `master`)
- **Fork the repository**: Develop on your own fork
- **Create feature branches**: Based off `develop`
- **Submit PRs**: To upstream `develop` branch

### Making Changes

1. **Create an issue** on GitHub first
2. **Create a feature branch**:
   ```bash
   git checkout -b branch_short_feature_description
   ```
3. **Make changes** following coding style
4. **Apply clang-format**:
   ```bash
   git ls-files -- '*.[ch]' | xargs $LLVM/bin/clang-format --style=file -i
   ```
5. **Build and test**
6. **Commit with DCO sign-off**:
   ```bash
   git commit -s
   ```

### Code Style Requirements

- **C code**: Similar to Linux kernel style (but use braces even for single statements)
- **Python**: Follow PEP8
- **Clang-format**: LLVM 12+ `.clang-format` file provided (required by CI)
- **EditorConfig**: Tab indentation (size 8) for C/H/TC/EV/S/HVC, spaces (size 4) for Python/Markdown
- **DCO sign-off**: Every commit must be signed (`git commit -s`)

### Submitting Changes

1. **Clean up commits**: Squash multiple commits, no merge commits in PRs
2. **Rebase on develop**:
   ```bash
   git fetch
   git checkout develop
   git pull origin develop
   git checkout branch_short_feature_description
   git rebase develop
   ```
3. **Push to your fork**:
   ```bash
   git push origin branch_short_feature_description --force-with-lease
   ```
4. **Create PR** to `quic/gunyah-hypervisor:develop`
5. **Fix CI failures**: All builds, tests, and static analysis must pass

---

## Code Organization

### Module Structure

Every module follows this standard structure:

```
module_name/
├── build.conf              # Build configuration
├── <name>.tc               # Type definitions (optional)
├── <name>.ev               # Event subscriptions (optional)
├── <name>.hvc              # Hypercall definitions (optional)
├── include/                # Public headers
│   └── asm/               # Architecture-specific headers (optional)
├── src/                    # C source files
│   └── *.c
├── aarch64/                # AArch64-specific code (optional)
│   ├── include/
│   ├── src/
│   └── <arch>.ev/.tc
├── armv8/                  # ARMv8-specific code (optional)
└── tests/                  # Test code (optional)
```

### Interface Definitions

Interfaces define contracts between modules. Located in `hyp/interfaces/`:

- Each interface has its own directory
- Contains `.tc` type definitions
- Modules implement or depend on interfaces
- 62 total interfaces covering: boot, threading, memory, objects, VMs, IPC, etc.

### Naming Conventions

- **Module names**: lowercase with underscores (e.g., `thread_standard`, `scheduler_fprr`)
- **Architecture prefixes**: `aarch64`, `armv8`, `cortex-a-v8_0`
- **Headers**: `asm/` for arch-specific, regular `include/` for common
- **Test files**: Named `test.c`, `*_test.c`, `*_tests.c`

---

## Custom DSL System

Gunyah uses custom Domain-Specific Languages (DSLs) for code generation, parsed with **Lark** and generated with **Cheetah3** templates.

### Type Definitions (.tc files)

**Purpose**: Define structures, enumerations, bitfields, and objects

**Example**:
```c
define thread_state enumeration {
	THREAD_STATE_INIT;
	THREAD_STATE_READY;
	THREAD_STATE_RUNNING;
	THREAD_STATE_BLOCKED;
};

define thread_t structure {
	state		type thread_state;
	priority	uint8;
	affinity	type cpu_index_t;
};
```

**Processing**:
- Grammar: `tools/grammars/typed_dsl.lark`
- Parser: `tools/typed/type_gen.py`
- Output: C structs, enums, unions in `build/gen/`

**Statistics**: 151 .tc files in the codebase

### Event Definitions (.ev files)

**Purpose**: Define event subscription system for module interactions

**Example**:
```c
subscribe boot_cold_init()
	priority first;

subscribe thread_context_switch_post(prev, next)
	priority 10;

subscribe irq_received[VGIC_MAINTENANCE_IRQ]()
	handler vgic_handle_irq();
```

**Processing**:
- Grammar: `tools/grammars/events_dsl.lark`
- Parser: `tools/events/event_gen.py`
- Output: Event dispatch code in `build/gen/`

**Statistics**: 128 .ev files in the codebase

### Hypercall Definitions (.hvc files)

**Purpose**: Define hypercall API, call numbers, parameters

**Example**:
```c
define addrspace_configure hypercall {
	call_num 0x15;
	addrspace	input type cap_id_t;
	vmid		input type vmid_t;
	res0		input uregister;
	error		output enumeration error;
};
```

**Processing**:
- Grammar: `tools/grammars/hypercalls_dsl.lark`
- Parser: `tools/hypercalls/hypercall_gen.py`
- Output: Hypercall stubs and dispatch code

**Statistics**: 20 .hvc files in the codebase

### Code Generation Flow

```
.tc/.ev/.hvc files
    ↓
Lark Parser (using grammar files)
    ↓
Intermediate Representation (IR)
    ↓
Cheetah3 Templates
    ↓
Generated C/H files in build/gen/
    ↓
Compiled into hypervisor
```

---

## File Types and Conventions

### File Extensions

| Extension | Purpose | Count | Tools |
|-----------|---------|-------|-------|
| `.c` | C source files | 194 | GCC/Clang |
| `.h` | C header files | 145 | GCC/Clang |
| `.S` | Assembly source | 13 | GCC/Clang |
| `.tc` | Type definitions (DSL) | 151 | type_gen.py |
| `.ev` | Event definitions (DSL) | 128 | event_gen.py |
| `.hvc` | Hypercall definitions (DSL) | 20 | hypercall_gen.py |
| `.conf` | Configuration files | 24+ | configure.py |
| `.py` | Python tools/generators | 25+ | Python 3 |
| `.lark` | Parser grammars | 3 | Lark |
| `.lds` | Linker scripts | 1 | Linker |

### Indentation and Formatting

**From .editorconfig**:
- **C/H/TC/EV/S/HVC**: Tab indentation, tab width 8
- **Python/Markdown**: Space indentation, size 4
- **Line endings**: LF (Unix)
- **Final newline**: Required
- **Trailing whitespace**: Trimmed
- **Charset**: UTF-8

**Clang-format**: Must be applied to all C/H files before commit

### Directory Naming

- Lowercase with underscores or hyphens
- Architecture suffixes: `-v8_0`, `-v8_2`, `-v9`
- Clear descriptive names: `scheduler_fprr`, `thread_standard`, `allocator_boot`

---

## Architecture and Platform Support

### Supported Architecture

**Primary**: ARM64 (ARMv8+)
- **Execution state**: AArch64 (64-bit)
- **Privilege level**: EL2 (Hypervisor mode)
- **Mode**: VHE (Virtualization Host Extensions) enabled by default
- **Isolation**: Stage-2 MMU for VM memory isolation

### Architecture Variants

| Variant | Path | Description |
|---------|------|-------------|
| aarch64 | `hyp/arch/aarch64/` | Base AArch64 architecture |
| armv8 | `hyp/arch/armv8/` | ARMv8 features |
| cortex-a-v8_0 | `hyp/arch/cortex-a-v8_0/` | Cortex-A ARMv8.0 |
| cortex-a-v8_2 | `hyp/arch/cortex-a-v8_2/` | Cortex-A ARMv8.2 |
| cortex-a-v9 | `hyp/arch/cortex-a-v9/` | Cortex-A ARMv9 |
| cortex-a53 | `hyp/arch/cortex-a53/` | Cortex-A53 specific |
| generic | `hyp/arch/generic/` | Generic fallbacks |

### ARM-Specific Features

| Feature | Module Path | Description |
|---------|------------|-------------|
| GICv3 | `hyp/platform/gicv3/` | ARM GICv3 interrupt controller |
| Arch Timer | `hyp/platform/arm_arch_timer/` | ARM architected timer |
| PMU | `hyp/platform/arm_pmu/` | Performance monitoring unit |
| RNG | `hyp/platform/arm_rng/` | Random number generator |
| TRNG | `hyp/platform/arm_trng_fi/` | True RNG |
| PSCI | `hyp/platform/psci_smc/` | Power State Coordination Interface |
| SMCCC | `hyp/platform/arm_smccc/` | SMC Calling Convention |
| FGT | `hyp/platform/arm_fgt/` | Fine-Grained Traps |
| SVE | `hyp/vm/arm_vm_sve_simple/` | Scalable Vector Extension |
| ETE/ETM | `hyp/platform/ete/`, `etm/` | Trace extensions |
| TRBE | `hyp/platform/trbe/` | Trace Buffer Extension |

### Platform Support

**Currently supported**: QEMU ARMv8.5-A virt machine
- Platform config: `config/platform/qemu.conf`
- Platform module: `hyp/platform/soc_qemu/`
- Memory: DDR at 0x40000000, 2GB
- Hypervisor LMA: 0x80000000
- GIC base: 0x08000000

**Future platforms**: Architecture designed for easy platform addition through modular abstraction

### Memory Management

- **Stage-2 Translation**: `hyp/mem/pgtable/armv8/`, `hyp/vm/slat/`
- **Page sizes**: 4K, 16K, 64K granules (configurable)
- **Address space**: Up to 48-bit physical addresses
- **Ownership tracking**: Memory database (`hyp/mem/memdb/`)

---

## Testing

### Test Infrastructure

**Test locations**:
- `hyp/core/tests/` - Core hypervisor tests
- `hyp/core/util/tests/` - Utility function tests
- `hyp/mem/memdb/tests/` - Memory database tests
- Module-specific tests in `<module>/tests/` or `<module>/test/`

**Test types**:
1. **Unit tests**: Embedded in modules as `*_test.c`, `*_tests.c`
2. **Integration tests**: Via QEMU platform testing
3. **Static analysis**: Klocwork, MISRA compliance

### Running Tests on QEMU

**Requirements**:
- QEMU v7.2+ (`qemu-system-aarch64`)
- Linux kernel with Gunyah support

**Build test configuration**:
```bash
./configure.py platform=qemu featureset=unittests-qemu quality=debug
ninja
```

**Testing procedure**:
1. Build hypervisor, resource manager, and C runtime
2. Package into `hypvm.elf`
3. Run on QEMU with test configuration
4. Verify hypervisor boot, Resource Manager start, and Linux guest boot

### CI/CD

- **GitHub Actions**: `.github/workflows/quic-organization-repolinter.yml`
- **Checks**: Build, test, code quality, static analysis
- **Pre-commit hooks**: Code formatting, commit message validation
- **Requirements**: All CI checks must pass before PR acceptance

### Debug Builds

Debug quality configuration (`config/quality/debug.conf`) includes:
- Verbose tracing (`VERBOSE=1`, `VERBOSE_TRACE=1`)
- Assertions enabled
- Larger stack sizes and trace buffers
- Optimization: `-O1 -g`

---

## Common Development Tasks

### Adding a New Module

1. **Create module directory** in appropriate location (`hyp/core/`, `hyp/mem/`, etc.)
2. **Create `build.conf`**:
   ```
   module <module_name>
   source src/*.c
   types <module_name>.tc     # If needed
   events <module_name>.ev    # If needed
   local_include
   ```
3. **Add interface definitions** in `hyp/interfaces/<interface_name>/`
4. **Create source files** in `src/` directory
5. **Create headers** in `include/` directory
6. **Add to featureset configuration** in `config/featureset/*.conf`
7. **Build and test**

### Modifying Type Definitions

1. **Edit .tc file** in module or interface directory
2. **Follow DSL syntax**:
   ```c
   define my_struct structure {
       field1  type uint32;
       field2  type some_type;
   };
   ```
3. **Rebuild** - Code generator runs automatically
4. **Check generated code** in `build/gen/`

### Adding Event Handlers

1. **Edit .ev file** in module directory
2. **Subscribe to events**:
   ```c
   subscribe event_name(param1, param2)
       priority <number>
       handler my_handler();
   ```
3. **Implement handler** in C source
4. **Rebuild** - Event dispatch code generated automatically

### Adding Hypercalls

1. **Edit .hvc file** in `hyp/core/api/` or appropriate module
2. **Define hypercall**:
   ```c
   define my_hypercall hypercall {
       call_num 0xNN;
       param1  input type cap_id_t;
       error   output enumeration error;
   };
   ```
3. **Implement handler** in C source
4. **Update resource manager** with matching API changes
5. **Rebuild** all components

### Debugging

**Enable verbose tracing**:
- Use `quality=debug` build
- Check trace output via `tools/debug/tracebuf.py`

**Using GDB with QEMU**:
```bash
qemu-system-aarch64 -s -S ... (other args)
# In another terminal:
gdb-multiarch build/qemu/gunyah-rm-qemu/debug/hyp.elf
(gdb) target remote :1234
```

**Vim syntax highlighting**:
- Install syntax files from `tools/vim/`
- Provides highlighting for .tc and .ev files

---

## Important Rules and Conventions

### Code Generation Rules

1. **Never manually edit generated files** in `build/gen/`
2. **Edit source .tc/.ev/.hvc files** instead
3. **Build system automatically regenerates** when DSL files change
4. **Check generated code** to verify output is correct

### Module Dependencies

1. **Use interfaces** for module contracts
2. **Declare dependencies** in `build.conf` with `base_module`
3. **Avoid circular dependencies**
4. **Keep modules focused** and single-purpose

### Configuration Rules

1. **Platform configs** define hardware-specific settings
2. **Featureset configs** select which modules to include
3. **Quality configs** control optimization and debugging
4. **Don't mix concerns** - keep configs focused

### API Compatibility

1. **Hypercall API changes** require updates in:
   - Hypervisor (`hyp/core/api/`)
   - Resource Manager (separate repo)
   - C Runtime (separate repo)
2. **Maintain backward compatibility** when possible
3. **Document breaking changes** in commits

### Memory Safety

1. **All memory has an owner** - tracked by memory database
2. **Use capability-based security** - objects accessed via capability IDs
3. **Stage-2 MMU** isolates VM memory
4. **Validate all guest inputs** - prevent injection attacks

### Security Considerations

1. **Minimal trusted computing base** - keep hypervisor small
2. **Validate all hypercalls** - check capabilities and parameters
3. **Isolate VMs** - use hardware virtualization features
4. **No speculation vulnerabilities** - use mitigations in `hyp/misc/spectre_arm/`

### Performance Best Practices

1. **Per-CPU data structures** - minimize contention (`hyp/core/cpulocal/`)
2. **Lock-free where possible** - use RCU (`hyp/core/rcu_bitmap/`, `rcu_sync/`)
3. **Ticket spinlocks** - fair scheduling (`hyp/core/spinlock_ticket/`)
4. **Fixed-priority scheduling** - real-time guarantees (`hyp/core/scheduler_fprr/`)

### Documentation Requirements

1. **Update relevant docs** when changing functionality
2. **API changes require** updates to `docs/api/gunyah_api.md`
3. **Complex algorithms need** comments explaining approach
4. **Public interfaces require** header comments

### Testing Requirements

1. **Add tests** for new functionality
2. **Update tests** when modifying existing code
3. **Run full test suite** before submitting PR
4. **CI must pass** - build, test, static analysis, style checks

### Git Commit Requirements

1. **DCO sign-off required** - use `git commit -s`
2. **Write good commit messages** - explain why, not just what
3. **One logical change per commit** - easier to review and revert
4. **Squash commits** before PR - clean history
5. **No merge commits in PRs** - use rebase

### Code Review Process

1. **Create GitHub issue** before starting work
2. **Discuss significant changes** before implementing
3. **Submit PR to develop branch** - not main/master
4. **Address review feedback** promptly
5. **All CI checks must pass** before merge

---

## Quick Reference

### Essential Commands

```bash
# Setup
. gunyah-venv/bin/activate
export LLVM=/path/to/llvm15/

# Configure
./configure.py platform=qemu featureset=gunyah-rm-qemu quality=production

# Build
ninja

# Clean
ninja -t clean

# Format code
git ls-files -- '*.[ch]' | xargs $LLVM/bin/clang-format --style=file -i

# Commit with sign-off
git commit -s
```

### Key Directories to Know

- `hyp/core/` - Core hypervisor functionality
- `hyp/mem/` - Memory management
- `hyp/vm/` - Virtual machine support
- `hyp/platform/` - Platform-specific code
- `hyp/interfaces/` - Interface definitions
- `config/` - Build configurations
- `tools/` - Build tools and code generators
- `docs/` - Documentation

### Key Files to Know

- `configure.py` - Build configuration script
- `.clang-format` - Code style configuration
- `.editorconfig` - Editor configuration
- `docs/api/gunyah_api.md` - Hypercall API reference
- `docs/build.md` - Build instructions
- `docs/test.md` - Testing instructions
- `CONTRIBUTING.md` - Contribution guidelines

### Getting Help

- **Documentation**: `docs/` directory
- **Issues**: https://github.com/quic/gunyah-hypervisor/issues
- **Related repos**: gunyah-resource-manager, gunyah-c-runtime, gunyah-support-scripts
- **Quick start**: https://github.com/quic/gunyah-support-scripts/blob/develop/quickstart.md

---

## Summary for AI Assistants

When working with the Gunyah Hypervisor codebase:

1. **Understand the modular architecture** - 165 modules with clear interfaces
2. **Respect the DSL system** - .tc/.ev/.hvc files generate code automatically
3. **Follow the build system** - Ninja preferred, three-parameter configuration
4. **Maintain code style** - Use clang-format, follow editorconfig
5. **Test thoroughly** - Unit tests, integration tests on QEMU
6. **Coordinate across repos** - API changes affect resource manager and runtime
7. **Use git hooks** - Pre-commit and commit-msg validation
8. **Sign commits** - DCO required for all contributions
9. **Target develop branch** - Not main/master
10. **Read the docs** - Comprehensive documentation in docs/

This is a production-grade hypervisor designed for security-critical applications. Code quality, testing, and security are paramount.
