# Runtime Value Boundaries

Choose native C++ API types according to the values an interface accepts, the ownership semantics it needs and whether it crosses the Lua VM boundary.

## Type selection

| Requirement | Type |
|---|---|
| Fixed fields or a fixed set of named choices | A struct, enum or concrete C++/SFML type |
| A finite choice of value types | `std::variant<T...>` |
| A value that may be absent | `std::optional<T>`; use `std::monostate` when `nil` is a variant alternative |
| Recursive JSON-compatible data without a VM | `RuntimeData` |
| Ownership of a known native object | A typed pointer with shared or weak ownership as required |
| Open script values, including native objects and references | `RuntimeValue` |
| Lua identity for equality, subscriptions or later calls | `RuntimeHandle` or `RuntimeIdentityPtr`, tied to one session |

Use `RuntimeValue` for open script boundaries such as event payloads, Blueprint pins and shared gameplay contexts. Convert to a concrete type before entering an algorithm with a fixed contract, keeping absence distinct from zero and from empty containers.

Reading an instance property that returns a `RuntimeValue`, an opaque identity or a `std::shared_ptr<T>` (including when wrapped in `std::optional<T>`) does not keep the property owner alive, whereas borrowed pointers still depend on their owner. For example, reading `event.instigator` returns the Actor to Lua without making that Actor retain the event; keep a separate reference to the event if you need its other fields later.

## Compiled native contracts

- **Compiled type schemas:** `<Runtime/TypeSchema.hpp>` defines recursive native type descriptions. `TypedDataService::compileType` parses a script description, and the typed overloads of `resolveTypedDataValue` and `resolveRuntimeTypedValue` reuse that compiled schema. Public entry points accepting mutable type tables parse the supplied description on each call.
- **Blueprint and Actor records:** Blueprint event descriptors, generated-class initialisation plans and ordered component definitions use native records. Fixed Actor events keep their typed arguments until event dispatch needs script values, whereas open Blueprint pins, defaults, multiple returns, shared local contexts and user fields retain dynamic value semantics. Native component copies reconstruct record values from their declared types before validation; caller-supplied component writes are strictly validated.
- **Numeric contracts:** `RuntimeNumber` is `std::variant<std::int64_t, double>`, also used by `GameplayNumber`. `AttributeSet` numeric access converts at the Lua field boundary, while `AbilitySystem` snapshots and notifications keep `RuntimeNumber` internally. Lua fields hold the `Current`-value storage, including direct writes and monitor notifications.
- **Cache ownership and `ClassDict`:** Component and event descriptor caches use Lua weak-key indexing. Private userdata owns their native records while associated Lua values live in userdata uservalues so GC and hot reload trace them (a C++ weak pointer is not a Lua weak reference). Session-owned class records keep explicit references and are cleared on shutdown. `ClassDict:getData` returns the original shared definition table; editing that table does not mutate loaded defaults or generated Lua methods.

## Lua value conversion

- **Variants and primitives:** Direct Lua calls pass a `std::variant` alternative as its actual value with no wrapper. Lua integers prefer integer alternatives and floating-point numbers prefer floating-point alternatives; fractional numbers are never truncated into integers. Strings and booleans require their exact Lua types, and native SFML types remain distinct even when sharing the same numeric shape.
- **Enum schemas:** An enum schema such as `{ enum = "Enums.Engine.Direction" }` resolves its constant module and validates values against the underlying scalar type. Calls and stored values carry the scalar directly, and values outside the named choices remain valid when their scalar type matches. A dictionary's optional enum `key` must explicitly declare `valueType = "string"` and remains string-keyed at runtime. Unions store their normal branch wrapper while passing only the restored value at runtime. See [Enum schemas](<../Lua and Blueprint Scripting/Blueprint Scripting/Metadata Schema and Decorators.md#enum-schemas>).
- **Pure-data conversion:** Used by `RuntimeData` and `BIND_CLASS(pure_data = true)`, pure-data conversion accepts `nil`, the registered JSON-null sentinel, booleans, finite numbers, strings, acyclic arrays and string-keyed maps. It rejects functions, native objects, cycles, invalid keys and unrecognised metatables.
- **Arrays vs maps:** An empty Lua `{}` converts as a map, while `{ n = 0 }` converts as an empty array. A non-negative integer `n` preserves array length and `nil` holes, and emitted arrays include `n`. Registered JSON array metatables are accepted, and map null entries use the registered JSON-null sentinel to preserve their keys.

## Native object wrappers

Returning a shared native object first reuses its existing Lua owner. Once that wrapper has been collected, sources exposing the [native Cast protocol](<Macro Reference.md#native-cast-declarations>) look up a registered writer via `ludorkDynamicTypeKey()`. The writer receives the source's static type key and an aliasing `std::shared_ptr` to its subobject; generated conversion bases enable statically checked pointer recovery (including non-zero multiple-inheritance offsets) while preserving the original control block.

- **Fallback behaviour:** A missing writer or unsupported source falls back to an ordinary static-type wrapper, including external bases such as `sf::Drawable` with neither a Cast protocol nor an existing Lua owner. Non-polymorphic value types use their declared static type without dynamic-writer registration.
- **Identity and cleanup:** The wrapper registers the exposed type and all conversion-base subobject addresses so repeated returns preserve Lua object identity. Lua callback adapters release captured references through the Cast protocol. Opaque Lua references preserve their original value and follow [Lua references and session lifetime](#lua-references-and-session-lifetime).

## Containers and views

- **Owning containers:** `RuntimeData` owns VM-independent data whose copies detach on mutation. The unbound C++ `RuntimeData::equals` method compares recursively with exact value types, ordered array elements and key-based map contents regardless of JSON object iteration order. `RuntimeValue` can own native objects without a VM or hold session-bound Lua handles; its `Array` is `std::vector<RuntimeValue>` and its `Map` is `std::unordered_map<std::string, RuntimeValue>`. Constructing from `RuntimeData` shares its containers, while the `Array` and `Map` constructors take ownership.
- **Borrowed views:** Read containers via `value.view().array()` or `.map()`, which return optional borrowed views. Array indexing and iteration yield `RuntimeValueView`, and `Map::find` distinguishes a missing key from a stored `nil`. Keep the owning source alive and unmodified while any view or borrowed string is in use. Views cannot be obtained from temporary owning values; call `toValue()`, `toArray()` or `toMap()` when ownership is needed.
- **Mutation and pure-data conversion:** `getMutableIf<Array/Map>()` materialises or detaches the container being modified. `toData()` shares an existing `RuntimeData` branch or recursively converts bridge containers, rejecting native objects and handles.

## Structured fields in C++

Use `ludork::runtime::StructuredArchive` to convert a record to and from a `RuntimeData` tree. Define `serialize` in the record’s namespace. The reader supplies a mutable record and the writer supplies a const record. Both use the same field names.

```cpp
#include <Runtime/StructuredArchive.hpp>

struct Label {
    std::string text;
    float opacity = 1.f;
};

template <typename T>
    requires std::same_as<std::remove_const_t<T>, Label>
void serialize(auto& archive, T& label) {
    archive.field("text", label.text);
    archive.defaulted("opacity", label.opacity, 1.f);
}

Label roundTrip(const Label& label) {
    using ludork::runtime::StructuredArchive;
    RuntimeData data = StructuredArchive::write(label, "Label");
    return StructuredArchive::read<Label>(data, "Label");
}
```

| Helper | On read | On write |
|---|---|---|
| `field(name, value)` | Requires the key to be present | Writes the field |
| `optional(name, value)` | Leaves the member unchanged if the key is absent | Writes the member even when equal to its initial value (writes `null` for an empty `std::optional<T>`) |
| `defaulted(name, value, fallback)` | Assigns `fallback` if the key is absent | Omits the field when equal to `fallback` |
| `present(name, opt)` | Resets `std::optional<T>` if the key is absent or `null` | Omits the key when empty; writes values including `false` and zero |
| `omitEmpty(name, container)` | Clears the container if the key is absent | Omits the key when the container is empty |

An explicit `null` still goes through type checking unless the member is `std::optional<T>`: for example, a missing `opacity` becomes `1.f`, zero stays zero and `null` fails; likewise `AutoTile.materialParameters` accepts an object and rejects `null`.

- **Direct map access:** Construct `StructuredArchive::Reader` from a borrowed `RuntimeMapView` or `StructuredArchive::Writer` from a writable `RuntimeData::Map`, followed by a diagnostic source name (which adds no field to the output and appears in nested error paths such as `Window.labels[0].text`). Only requested fields are read. Use `reader.record("fonts").required<RuntimeArrayView>("value")` to borrow a required nested array without copying, `valueOr<T>(name, fallback)` to fall back only when a key is absent, `find(name)` to get an optional borrowed view distinguishing absent keys from explicit `null`, and `findAs<T>(name)` to get a borrowed pointer for an exact storage type (`nullptr` on a missing key or type mismatch, useful when both indicate a cache miss). Keep the source alive and unchanged while using these views and pointers.
- **Tuples:** `StructuredArchive::tuple(source, a, b, c)` builds a `RuntimeData` array in argument order (order matters when the array forms part of a cache key).
- **Supported types:** Use `std::vector<T>` for arrays, `std::array<T, N>` for fixed lengths and `std::unordered_map<std::string, T>` for objects. `RuntimeNumber` preserves the distinction between integers and floating-point values. The integer codec accepts `std::int8_t` and `std::uint8_t`, whereas character types (`char`, `wchar_t`, `char8_t`, `char16_t`, `char32_t`) require an explicit codec.
- **Scoped enums and SFML types:** To store a scoped enum `E` as its underlying integer, define `void validateArchiveEnum(E value, const std::string& source)` in its namespace or as a friend of the enclosing class. It runs on both reads and writes and must throw `std::invalid_argument` for any value outside the allowed set (including gaps between members); otherwise provide a `StructuredCodec<E>` specialisation or compilation fails. Include `<Runtime/Graphics/StructuredTypes.hpp>` for SFML vectors, rectangles and colours (four integer RGBA channels in `0..255`; pass `StructuredCodec<sf::Color>::Channels::RgbOrRgba` as the third argument to `read<sf::Color>` to accept RGB with an implicit alpha of 255).

## Lua references and session lifetime

Ordinary argument and result passing preserves `RuntimeValue` directly. For explicit conversion and Lua-reference operations, include `<Runtime/RuntimeReference.hpp>`:

| Operation | Behaviour |
|---|---|
| `intern` | Obtains the handle required by `get`, `set` and `invoke`; reuses an existing handle or creates a new Lua table from an owning container |
| `retain` | Keeps scalars and existing non-scalar handles; converts owning containers to new Lua tables |
| `snapshot` | Copies ordinary acyclic arrays or string-keyed maps while preserving nested function and object references; other tables and opaque-identity bindings keep their identity |
| `data` | Converts to pure data, rejecting native objects and non-convertible references |

`snapshot` preserves array length through `n`, omits `nil` map fields and is independent of class and instance default cloning.

Lua calls preserve all return values (including intermediate and trailing `nil`) and propagate errors. Handles cannot cross Lua VMs and become invalid when their session closes. An empty handle or identity pointer wraps as `nil` in `RuntimeValue`.
