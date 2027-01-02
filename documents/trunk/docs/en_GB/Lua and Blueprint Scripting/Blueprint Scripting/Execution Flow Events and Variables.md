# Execution Flow, Events and Variables

Blueprints define class defaults and visual event graphs in `Data/Blueprints`, while Common Functions provide reusable graphs shared across Blueprints. See [Blueprints, Common Functions and Actors](<../../Editor User Guide/Blueprints Common Functions and Actors.md>) for editor usage. Script Mixin Blueprints define their events in [Lua](<../Script Mixins/Authoring Workflow.md>) and do not execute graphs.

## Blueprint compilation

**Export** translates each connected event into a Lua method or function — for example, a branch connecting only its true output becomes a Lua condition guarding the next call. The game loads the generated Lua and metadata on first use and invokes those methods directly rather than traversing saved graph links.

Export writes `compiledContent` at the root of each Blueprint and Common Function JSON file and inside each existing `members.<ID>._graph` in General Data. The object contains exactly two fields: `lua` holds the generated class or functions, and `meta` holds code returning a pure `_METADATA` table. The game selects its loader from the field types; both fields must be arrays of source lines or both must be Base64-encoded bytecode strings.

In editable projects, each field is a non-empty, ordered array of strings starting with a generated-code comment. Each element stores one line of Lua source without a trailing newline (blank lines are `""`), and Export wraps long lines during generation. Before passing the code to `luac` or loading it, the editor and runtime join the elements in order with a single LF (`\n`) between lines.

Keep the complete JSON file in version control: edit the graph, attributes or Mixin source and run **Export** to regenerate both arrays rather than editing generated code by hand. If an existing project still uses an older format, run **Export** again before playing or packaging. For bytecode options, see [Packaging Blueprint code](<../../Editor User Guide/Run Debug and Package.md#packaging-blueprint-code>).

Export also writes the Lua used by the [Blueprint debugger](<../../Editor User Guide/Run Debug and Package.md#blueprint-debugger>) to `EditorCache/BlueprintDebug.json`. Ordinary Play and packaging use the embedded code without per-node debugging calls and do not require this cache.

The editor stores [breakpoints and watches](<../../Editor User Guide/Run Debug and Package.md#debugger-settings>) separately in `EditorCache/BlueprintDebuggerSettings.json`. Export does not replace these settings.

Live Debug checks the cache before launch. If it is missing or damaged, run **Export** again. When a graph first loads, its `lua` and `meta` sources must match the export that produced the debug code. A mismatch stops that graph from loading. Check for [a user data file overriding the project resource](<../../Editor User Guide/Project Settings and Asset Layout.md#runtime-resource-lookup>), then run **Export** and restart Play.

- **Invalidation on save**: Saving a change to a graph's behaviour or class definition clears the stale output for that resource; moving nodes alone preserves it.
- **Incremental export**: Export checks parent classes, Mixin paths, metadata, enum and type declarations, the generator and existing generated content, regenerating missing or edited output while leaving unchanged files untouched. Changing only a handwritten Lua method body follows normal Lua hot-reload rules.
- **Validation and errors**: Export checks both embedded chunks and the debug code with `luac -p` before writing the batch. If compilation fails, fix the reported resource, event or node and export again. Loading missing or invalid generated content at runtime raises an error; rebuild the package after fixing the project.

## Events

An event is declared with `type = "event"`. Its Event entry node exposes ordered parameter outputs and a single execution output.

- **Local execution and fallback**: The execution connection selects the first node to run. If it is unconnected, the local graph does not execute; a class Blueprint then searches its parent chain for an implementation, skipping empty ancestor graphs. Common Functions and General Data graphs have no inherited-event fallback.
- **General Data member graphs**: General Data graphs run as synchronous abilities rather than inherited Blueprint events. `Source.Gameplay.GeneralDataGraphAbility` activates the selected graph with `GameplayEventData` as its owner. A `null` start node returns `NoGraph`. Latent nodes are invalid inside General Data graphs, and runtime errors propagate to the caller.

For a custom member ability, load the `Global.Blueprint` module as `Blueprint`. `Blueprint.Functions(member._graph, generalType, memberID)[eventName]` selects the generated function. Pass the exact type key and member ID separately. Events on the same member share the cached function table. For example, `Blueprint.Functions(member._graph, "Item", "BreakWall").onUse` selects the use event for the Magic Tower wall-breaking item.

## Parent event calls

New graph-mode Blueprints and newly added local event graphs initialise with an `Event → Parent` connection whenever an ancestor declares the same event, with initial data links forwarding each event parameter to the matching Parent input. A parent Blueprint's custom event without a metadata signature has no parameter inputs. Existing graphs are not populated automatically, and Script Mixin graphs are inactive.

A Parent node has one execution input, one execution output, typed data inputs matching the event parameters, and no receiver or return-data pins. It resolves the event implementation above the class that owns the current graph.

- **Argument resolution**: Each input supplies its connected value or unconnected default. The argument array follows `SUPER` length and fallback rules: missing or `nil` arguments can fall back to the caller's event context.
- **`nil` holes and overrides**: A `nil` input does not clear the original event argument, and values after a `nil` hole are subject to the same array-length boundary. Non-nil arguments within that boundary — including `false` — override the corresponding event values.

[GlobalFunctions.Utils.SUPER](<../Node Functions/Utils.md>) invokes a parent event from Lua or Blueprints via `SUPER(obj, params)`. Ordinary instance methods use the `self` input described under [Instance method receivers](<#instance-method-receivers>).

## Common Functions

`Global.Data.GetCommonFunction(name)` resolves a compiled Common Function by its path relative to `Data/CommonFunctions` without the extension, raising an error if the resource or entry is missing. Calling the returned function yields the last node's return values directly, whereas `GlobalFunctions.Utils.RunCommonFunction(name)` invokes it and packs all results into a table whose `n` field counts every return position (including intermediate and trailing `nil` values; unpack with `table.unpack(results, 1, results.n)`). Nested calls share the caller's local variables and owner, including `SELF` and the default instance-method receiver.

## Execution semantics

Node metadata and graph links govern how execution flows through a graph:

- **`Pure = true`**: Removes execution input and output pins. Having return values does not imply purity.
- **`ExecSplit`**: Maps named execution outputs to runtime return values.
- **`Latent`**: Returns an `Engine.AsyncOperation`. When a reported state matches several outputs, their branches run in the order declared in `LatentStates`. A loop containing asynchronous work waits for each iteration to finish before continuing.
- **Re-entrancy suppression**: In graph mode, an instance ignores repeated triggers of the same event while it is running or has pending latent work. Other instances and events run independently.
- **`LoopNode`**: Declares loop-body and completion execution outputs. See [`ForEach`](<../Node Functions/Container.md#container>) for array lengths, empty positions and iteration order.
- **Pin cardinality**: Data links connect compatible typed pins, and execution links connect flow pins. Each execution output accepts one connection; execution inputs accept multiple. Data outputs accept multiple connections; each data input accepts one.

### Cancelling latent execution

Call `operation:cancel()` or `Engine.latentManager:cancel(operation)` to cancel a pending operation and stop all executions waiting on it (cancelling a completed operation has no effect). If a branch cancels the pending operation or destroys the owning Actor, that execution skips remaining nodes, other matching branches, subsequent loop iterations and completion callbacks.

If a branch raises an error, only the failing execution stops receiving updates; other executions waiting on the same operation remain subscribed. See [AsyncOperation](<../Global and Core Modules/Core Modules/Engine/Events and Module Root.md#asyncoperation>) for the shared Lua and Blueprint operation contract.

If your Lua code suspends a coroutine inside a Blueprint event, the same event on that instance stays locked until execution ends. To cancel a [scheduled task](<../../Getting Started/Ludork Lua Advanced.md#cooperative-tasks-and-file-batches>), use `asyncio.cancel_task(task)`. For a coroutine you manage directly, use `coroutine.close(thread)`. Dropping the last reference does not guarantee immediate release of the event lock.

## Instance method receivers

Every instance-method node exposes a typed `self` input, including methods inherited by the current Blueprint. An explicit connection or entered value selects the receiver; if neither is set, the declared `"self"` default resolves to the graph owner. Connected `nil` values, incompatible receivers and missing owners raise an error before the method runs.

- **Parameter layout**: Short method names, `self.method` and fully qualified paths share one parameter order and pass the receiver once. Saved `params` place the receiver at index `0`: a stored `"self"` selects the owner, while an unset entry uses the declared default. Parameter links use the same zero-based indices. Static functions and event payloads have no receiver slot.
- **General Data graphs**: In General Data graphs, the owner is `GameplayEventData`. Connect its `target` (or another object) to `self` when calling an Actor method.

## Typed connections

The graph validator checks data pin connections against the declared types:

- **Unions**: A value connects to a union when at least one branch accepts its type. A union output connects only when the target accepts every branch.
- **Containers**: Lists, dictionaries and tuples apply compatibility rules recursively.
- **Inheritance**: Derived types connect to their declared bases.
- **Numbers and vectors**: `int` connects to `float`, whereas `float` to `int` and conversions between distinct SFML vector types are rejected.
- **`any`**: Allows dynamic connections whose actual runtime values are checked on invocation.
- **Enums**: Enum pins preserve their enum schema but check compatibility using the module's underlying `string`, `bool`, `int` or `float` type. They connect to compatible scalar pins and other compatible enums, including inside containers and unions. Integer enums connect to `float` inputs; `float` enums cannot connect to `int` inputs. Values do not need to match a current named choice.

**Cast To** checks whether an object belongs to a particular class. Choose a native class, a Lua class or a project Blueprint as the target. The pure node has one data input (`value`) and a typed output (`result`). It returns the same object for the target class or a subclass, and `nil` for an empty input or an incompatible object. Test the result with **Is Valid Value** and use **IF** before calling a method on it. Classes marked `StaticOnly`, such as `GlobalCore.Display`, provide callable functions but cannot be Cast targets.

For example, connect an `Actor` output to **Cast To Character**, then use the resulting `Character` pin to call methods that require a `Character` receiver. For a project Blueprint, check its full path in the node title (for example `Cast To Actors/Guard`). Two Blueprints with the same parent remain distinct classes, so casting between them returns `nil`. If the target class is missing, fix the node before exporting.

> **Note:** Incompatible connections appear in red after loading or pasting a graph, with a tooltip explaining the mismatch. Fix them before performing a normal save.

## Defaults and references

New inputs start with their declared default or a valid literal for their type; object and function inputs without either stay unset. Saved literals must match the declared type, even when the pin is connected. Invalid literals appear as errors and block normal saving, and connected values are checked at runtime. See [Functions and events](<Metadata Schema and Decorators.md#functions-and-events>) for metadata default and return declarations.

Each time a node uses a container or other mutable value from an unconnected input, it receives a fresh copy. The input expression is evaluated once when the generated code loads; copies preserve references to Actors, components and resources, whereas inputs connected to the same output share its result.

An enum selector displays keys and saves the underlying scalar value, rereading the enum file whenever the selector opens or regains focus. An unknown saved value stays preserved with an informational message, whereas a value of the wrong scalar type is invalid. Plain-text inputs expect the scalar value, not the displayed key. See [Enum schemas](<Metadata Schema and Decorators.md#enum-schemas>) for module and metadata examples.

## Class attributes

A Blueprint stores attribute values in `attrs` and declares newly introduced variables in a sibling `attrDefs` object with an explicit `type`; **Add Attribute** writes both. Inherited metadata, Script Mixin and ancestor Blueprint fields already carry declarations, so a child Blueprint overrides only the value in `attrs`. Field access nodes and Actor Info use that inherited type, including enum identity and nested container types.

Actor Blueprints declare [named components](<Metadata Schema and Decorators.md#named-actor-components>) in `components`. Component member overrides are keyed by name in `componentOverrides`. Export after changes and restart the game to use the updated class.

> **Important:** Missing declarations, incompatible values and duplicate declarations fail both editor and runtime loads. Neither global save nor **Save Invalid Blueprint** bypasses class schema validation.

Map Actor overrides validate against the same resolved class schema. See [Blueprint attribute declarations](<Metadata Schema and Decorators.md#blueprint-attribute-declarations>) for JSON examples.

## Class definitions and session lifetime

`ClassDict` instances within one Lua VM share resolved classes and definition tables, and the VM caches generated functions. After changing Blueprint definitions or graphs, export the project and restart the game; [Lua hot reload](<../Lua Runtime and Modules.md#lua-hot-reload>) updates compatible handwritten functions only.

On native platforms, Default Gameplay can pre-decode Blueprint definitions from files already read during initial loading (up to 64 KiB per file and 512 KiB in total), leaving remaining definitions to decode on demand. If preparation fails, the loader retains the original bytes so the error is reported when that class is requested.

`Global.Blueprint.PrepareClass(content, path)` takes the exported `compiledContent` table and full class path, preparing the Lua and metadata chunks without executing them or loading the parent class. It returns no value, raises an error on malformed input and is skipped while the Blueprint debugger is attached. A subsequent `Global.Blueprint.LoadClass(content, path)` reuses those prepared chunks only when the table, path, encoding and sources match.

`ClassDict:getData(path)` — also exposed as `Global.Data.GetClassData(path)` in Default Gameplay — uses the same resolution path as `get` and returns the resolver's JSON definition table. Unknown paths raise an error, and Lua module classes without a JSON definition return `nil`. Repeated reads within one VM return the same table, so use `copy` or `deepcopy` when you need an independent copy.

Changing the returned table affects subsequent reads of the definition, but new instances and event queries continue using the loaded class, its instance defaults and its generated methods.
