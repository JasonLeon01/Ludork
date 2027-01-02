---
name: ludork-native
description: Implement or review Ludork first-party C++ and Objective-C++ changes in Game, the application host, platform adapters and native tools. Covers type ownership, implementation boundaries, casts and native build wiring.
---

# Ludork native code

Locate the owning target and its direct consumers before splitting or moving files. Follow the [documentation workflow](../../../AGENTS.md#documentation-workflow) for `Native C++ Development/Build and Module Layout.md`. Read “Native pointer casts” for registration and ownership changes.

## Select the owner

- `Game/Application/` hosts the game. `Game/Engine/Standard/` owns the Lua session and Standard extensions. `Game/Engine/Runtime/` owns shared values, conversion and VM services. Handwritten Core code accesses the VM through Runtime APIs. Keep direct Lua, LuaSF and LuaGlue dependencies out of handwritten Core code.
- For [compiled Blueprints](../ludork-bindings/SKILL.md#blueprint-compilation), `RuntimeProviders.installBlueprint(classDataByPath)` registers the definition lookup. [Blueprint runtime](../../../Game/Engine/Runtime/src/Blueprint/) resolves classes, attaches Mixins and dispatches methods. [LatentManager](../../../Game/Engine/Runtime/src/Async/LatentManager.cpp) schedules Lua callbacks. Preserve session teardown and cancellation without attaching executable graph objects to Actors.
- Under `Game/Engine/Source/`, check the actual owning module. Engine lives under `Core/`, GlobalCore under `Global/`. For bound declarations use [ludork-bindings](../ludork-bindings/SKILL.md). For Standard and gameplay semantics use [ludork-lua](../ludork-lua/SKILL.md).
- Check CMake source discovery and platform guards for each moved translation unit. For networking, use [ludork-server](../ludork-server/SKILL.md) and confirm the build actually enables the affected transport. Use a child `CMakeLists.txt` and `target_sources` to separate responsibilities within a target where useful. Include only the platform sources and libraries that belong in that build.

## Types and files

- Keep independent classes, components and bound types (including `BIND_CLASS` structs) in class-named files. Split declarations together with out-of-line definitions. Preserve existing partial layouts and explicit defaulted/deleted semantics.
- Host-private types and files use the `Impl` suffix, including components owning part of a host's state or behaviour. Use `HostImpl.hpp` for `Host::Impl` and `Impl`/`impl` for wrappers, accessors and members. Preserve public names, true runtime services, meaningful data records, resource leases, guards and independent tools.
- Nest an external struct or enum under its sole direct class or struct consumer if dependency direction permits. Count host and Impl separately. Count a consuming base with its derived consumers, but keep siblings distinct. Include declarations, implementation uses, aliases, inferred values and member lambdas. Exclude includes, forward declarations and transitive uses. Free functions do not add consumers and qualify the type through its owner.
- Leave shared, unused, local and already nested types in place. Use the least access required. Nested bound types must remain publicly accessible with unchanged Lua root names. Never reverse implementation or module dependencies to force nesting.

## Dependencies and lifetime

- Include direct dependencies after a split and remove superseded aggregate headers. Public headers must compile alone. Include complete definitions for bases and by-value members, using forward declarations only where C++ and binding requirements permit.
- Keep complete file-level private type definitions under `src/` in private `.hpp` files, with explicit non-template methods in `.cpp` or the platform’s Objective-C++ `.mm` file. Keep field initialisers and the placement of `= default` and `= delete`. Small function-local types may stay local. Templates follow definition-visibility requirements.
- Use named namespaces in private headers. No anonymous namespaces or global `using namespace` there. In a `.cpp`, keep file-local helpers in at most one continuous anonymous namespace. Remove using-only anonymous blocks and their directives or declarations, then qualify affected names.
- Dependencies point down. Public headers cannot include private headers. Child implementations cannot include parent source headers, even via include-root shortcuts. Put shared neutral types and interfaces in the lower layer. A host-dependent companion defining `Host::Impl` stays beside the host and out of independent layers.
- Keep RTTI disabled and exceptions enabled. Use `ludork::Cast<T>` for checked downcasts and cross-casts, and implicit conversion or `static_cast` for known upcasts. Do not use `typeid`, `dynamic_cast` or `std::dynamic_pointer_cast`.
- In classes declared with `LUDORK_CAST_DERIVED`, call the first base class through the generated private `Super` alias. Keep the base class name for later bases and for grandparent calls where `Super::` would resolve to a different override. Constructor initialiser lists keep the base class name.

## Verify

Run `clang-format -i` on each changed first-party C++ source/header. For paths outside Game, pass `--style=file:Game/.clang-format` from the repository root. Exclude third-party and generated files. Use [ludork-verify](../ludork-verify/SKILL.md) for builds and boundary checks. For changes to callbacks, state lifetime or threading, exercise teardown or invalidation during the affected operation.
