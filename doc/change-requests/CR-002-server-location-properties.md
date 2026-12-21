# CR-002: Map server-location properties to process variables

- Synopsis: Behaviour change: the DOOCS adapter binds existing properties of the
  DOOCS server location to process variables in both directions. A mapping
  location named `._SVR` denotes the existing server location.

- Baseline: 0d114cda85ba430ce5973dd3e488d5cbcf2b60ef

- Status: IN PROGRESS

## Requirements

The mapping XML can bind process variables to properties that already exist on
the DOOCS server location.

- A DOOCS server names its own location `<server name>._SVR`. In the mapping
  XML, a `<location name="._SVR">` entry denotes that existing `EqFctSvr`
  location, not a location created by the adapter.
  - `._SVR` is the name suffix without the server-name prefix; the adapter
    resolves it to the server location through the DOOCS server-location API.
  - Its children are the mapping XML's property elements (`<property>`,
    `<D_spectrum>`, `<D_array>`, `<D_xy>`, `<D_ifff>`, `<D_iiii>`,
    `<D_imagec>`); the existing attribute and type support applies, except as
    stated below.
  - Process variable sources are absolute paths. A relative source would
    resolve to `/._SVR/<source>`, which no process variable has, so a relative
    source is rejected at parse time.
  - `<import>`, `<set_error>` and a `code` attribute are rejected under `._SVR`.
  - Attributes that configure a created property (history, write access,
    persistence, publication, description, unit and source defaults) are not
    applied to the existing property; its access mode, metadata, persistence and
    publication remain those of the existing property. The parsed mapping
    attributes still enter the existing reverse-mapping bookkeeping like those
    of any other location.
- The adapter verifies each mapped property against the existing
  server-location property:
  - the property must exist under its name as written in the mapping XML;
  - the existing property's DOOCS data type must match the type the mapping
    entry describes.
  - A missing property or type mismatch fails server start-up with a
    `logic_error` naming location, property and reason.
- The adapter never creates or removes a DOOCS property and never changes the
  access mode, metadata, persistence or publication of an existing
  server-location property.
- The adapter binds the property to its mapped process variables and
  synchronises them:
  - When the application starts, each mapped process variable holds the
    property's current value, copied at start-up into writable process
    variables.
  - A change written through DOOCS updates the process variable with a new
    version number.
  - A process variable change updates the property through its normal DOOCS
    `set()`, so persistence, publication and DOOCS subscribers see it.
  - A property that DOOCS exposes read-only is never written from a process
    variable. A process variable that is not writable is not written from the
    property, at start-up or on a DOOCS change. A process variable that is not
    readable does not update the property.
- A change made through DOOCS is visible in the process variable after at most
  the configured poll period.
- The global mapping XML root element `<server_property_poll_period>` sets the
  poll period in milliseconds; default 100. A non-integer, zero, negative or
  non-numeric value fails mapping parsing with `std::invalid_argument`.

## Specifications

### VariableMapper (modified)

Location: include/VariableMapper.h (modified), src/VariableMapper.cc (modified),
xmlschema/doocs_variable_tree.xsd (modified)

- `std::chrono::milliseconds getServerPropertyPollPeriod() const` (new): Returns
  the poll period, stored as a `VariableMapper` member outside
  `PropertyAttributes`; default 100 ms. `clear()` resets it to 100 ms.
- `prepareOutput(...)` (changed):
  - Parses the root-level `<server_property_poll_period>` element as integer
    milliseconds; a non-integer (including a fractional value), zero, negative
    or non-numeric value throws `std::invalid_argument`. This parser is the
    validation point; the schema only declares the element type.
  - For a `._SVR` location, rejects a relative process-variable source
    (`source`, `x_source`, `y_source`, `i1_source`, `f1_source`, `f2_source`,
    `f3_source`, `startSource`, `incrementSource`, `is_writeable_source` and
    `macro_pulse_number_source`), `<import>`, `<set_error>` and a `code`
    attribute with `std::invalid_argument`.
  - Parses `._SVR` property descriptions otherwise normally, carrying
    `location = "._SVR"`.
- `doocs_variable_tree.xsd` (changed): Adds a dedicated
  `server_property_poll_period` element of type `xs:positiveInteger` (optional,
  at most once) at the end of the `Device` sequence after `import`, not to the
  shared `PropertyDetails` group.

### DoocsPVFactory (modified)

Location: include/DoocsPVFactory.h (modified), src/DoocsPVFactory.cc (modified)

- `static int expectedDoocsDataType(const PropertyDescription& description,
  DoocsUpdater& updater)` (new): Returns the DOOCS data type a description maps
  to; shared by `DoocsPVFactory` and `ServerPropertyBinding`. For
  `AutoPropertyDescription` it depends on the mapped process variable's value
  type and sample count, obtained through `DoocsUpdater`. Covers the existing
  mapping rules for all supported description types and data types. A string
  mapping entry accepts both `DATA_STRING` and `DATA_TEXT`.
- `create()` and `autoCreate()` (changed): Use `expectedDoocsDataType()` instead
  of duplicating the mapping.

### ServerPropertyBinding (new)

Location: include/ServerPropertyBinding.h (new), src/ServerPropertyBinding.cc
(new)

- Binds one existing server-location property to the process variable or
  variables of one `PropertyDescription`; a compound description (for example
  `D_xy` or `D_ifff`) maps several process variables.
- `ServerPropertyBinding(doocs::Property& property,
  std::shared_ptr<PropertyDescription> const& description,
  DoocsUpdater& updater)` (new):
  - The caller has resolved the property by name; the constructor verifies its
    DOOCS data type against `expectedDoocsDataType()` and throws
    `ChimeraTK::logic_error` on mismatch.
  - Exchanges data through the DOOCS generic RPC handlers
    `Property::get(EqAdr*, EqData*, EqData*, EqFct*)` and
    `Property::set(EqAdr*, EqData*, EqData*, EqFct*)`, passing a locally
    constructed `EqAdr` naming the server location and property; `EqData` is the
    DOOCS value container spanning all data types. No concrete DOOCS property
    class is inspected.
  - A `get()` is called with a non-null empty `EqData` input; an error in the
    returned `EqData` is logged and skips the process variable update. An error
    in the result `EqData` of `set()` is logged; the property is read back and
    the reported value is used as the last known value.
  - Obtains the process variable or variables through
    `DoocsUpdater::getMappedProcessVariable()`; registers an updater callback
    with the server location as the locking `EqFct` when the property is
    writable and the process variable is readable.
  - Copies the property value into writable process variables at start-up with a
    new version number, before the uninitialised-variable write in
    `DoocsAdapter::postInitEpilog()`, and records the property value as last
    known.
- `void updateProperty()` (new): Runs as a `DoocsUpdater` callback with the
  server-location lock already held by `DoocsUpdater::updateLoop()`, so it does
  not lock again. Skips the `set()` when every mapped process variable value
  equals the corresponding last known payload component, so a value written
  from DOOCS does not echo back. Otherwise reads the property with `get()` to
  obtain its metadata, replaces only the payload for the mapped process
  variables, calls `set()`, reads the value back and records it as last known.
- `void poll()` (new): Takes the server-location lock with `EqFct::get_lock()`,
  reads the property with `get()`, compares the payload with the last known
  value and writes a changed value to writable process variables with a new
  version number derived from `Property::get_timestamp()`. Does not write when
  unchanged or when the process variable is not writable.

### ServerLocationBinding (new)

Location: include/ServerLocationBinding.h (new), src/ServerLocationBinding.cc
(new)

- Owns all server-property bindings of the `._SVR` location and the polling
  thread.
- `ServerLocationBinding(EqFct& serverLocation,
  std::list<std::shared_ptr<PropertyDescription>> const& descriptions,
  DoocsUpdater& updater)` (new): Resolves each description to the existing
  property on `serverLocation` under the description's name and creates a
  `ServerPropertyBinding`; throws `logic_error` if a property is missing or its
  data type mismatches.
- `void start(std::chrono::milliseconds period)` (new): Starts one background
  thread that calls `poll()` on each binding every period; sets the thread name
  like `DoocsUpdater`.
- `void stop()` (new): Interrupts and joins the polling thread. `poll()` takes
  the location lock per property and the thread holds no location lock between
  bindings; `stop()` must be called without holding the server-location lock.
- `~ServerLocationBinding()` (new): Calls `stop()`.

### DoocsAdapter (modified)

Location: include/DoocsAdapter.h (modified), src/DoocsAdapter.cc (modified)

- `~DoocsAdapter()` (declared new, defined in src/DoocsAdapter.cc): Allows the
  header to hold `std::unique_ptr<ServerLocationBinding>` with a forward
  declaration and resets the binding after stopping it.
- `postInitEpilog()` (changed):
  - Skips `._SVR` in automatic location creation.
  - Resolves the server location with the DOOCS server-location API
    (`get_syslocation()`); if a `._SVR` mapping exists without a server
    location, or a property is missing or mismatched, start-up throws
    `logic_error` naming location, property and reason.
  - Creates the `ServerLocationBinding` before uninitialised variables are
    written, so the start-up copy is the property value rather than zero.
  - Starts the polling thread after application and updater start, with the
    period from `VariableMapper::getServerPropertyPollPeriod()`. No binding or
    thread is created when there are no `._SVR` descriptions.
- `eqCancel()` (changed): Calls `stop()` on the server-location binding, when
  one exists.
- `std::unique_ptr<ServerLocationBinding> _serverLocationBinding` (new): Owns
  the server-location binding.
- `findReverseMapping()` (unchanged behaviour): `._SVR` descriptions pass
  through like other descriptions, so the existing rejection of a process
  variable mapped to more than one writable property also applies to them.
- Both binding constructors throw `logic_error` whose message names the
  server-location name, the property and the reason.

## Test plan

- `tests/src/testServerPropertyBinding.cpp` (new)
  - `startupAndDirections`: Binds existing scalar properties of different types
    (double, int, string as `D_string` and `D_text`) to process variables and
    checks the start-up copy, the process-variable-to-property direction through
    `DoocsUpdater::update()` with the location lock held, the property-to-
    variable direction through `poll()`, the new version number, no write on an
    unchanged poll, echo suppression after a process-variable write, and that a
    read-only property and a non-writable process variable are not written.
    - Covers `ServerPropertyBinding` and `ServerLocationBinding` type-generic
      exchange, direction rules, version numbers and echo suppression; uses the
      `doocs::EqFctTest` and `DoocsUpdater updater(csManager)` construction of
      `testDoocsPVFactory.cpp`.
  - `compoundTypes`: Binds existing `D_array`, `D_spectrum`, `D_xy`, `D_ifff`,
    `D_iiii` and `D_imagec` properties to the matching process variables and
    checks both directions, payload conversion and preserved metadata.
    - Covers all supported compound description kinds and
      `DoocsPVFactory::expectedDoocsDataType()`.
  - `typeAndNameMismatch`: Checks that a missing property (in
    `ServerLocationBinding`) and a wrong DOOCS data type (in
    `ServerPropertyBinding`, for scalar and compound descriptions) each throw
    `ChimeraTK::logic_error` whose message names location, property and reason.
    - Covers the verification requirements; the location binding owns the name
      lookup and the property binding the type check.
  - `stopPoller`: Starts and stops the poller and checks that a DOOCS-side
    property change is no longer propagated after `stop()`, and that destroying
    the binding stops an unstopped thread.
    - Covers `ServerLocationBinding::start()`, `stop()` and the destructor.
- `tests/src/serverTestServerLocationProperty.cpp` (new), with
  `tests/serverTestServerLocationProperty.conf` (new) and
  `tests/serverTestServerLocationProperty-DoocsVariableConfig.xml` (new)
  - `serverLocationBinding`: Places `<location name="._SVR">` with
    `<property name="T_ZERO" source="/DOUBLE/BIDIRECTIONAL"/>` and a short
    `<server_property_poll_period>` in the mapping XML, and a non-default
    `T_ZERO` for the server location
    `serverTestServerLocationProperty._SVR` in the `.conf`. Checks that start-up
    copies `T_ZERO` into the application's process variable, a DOOCS write
    reaches the application through the polling thread, an application write
    reaches `//serverTestServerLocationProperty._SVR/T_ZERO`, no extra `._SVR`
    location or property is created, and different property-configuring
    attributes in the mapping leave the existing property's access mode,
    description and persistence unchanged.
    - Covers the wiring in `DoocsAdapter`, polling, the XML configuration, the
      ignored attributes and the no-create requirement; uses the
      `ReferenceTestApplication` process variables provided by the standard
      test fixture.
  - `otherPropertyType`: Maps the string property `SVR.PROGRAMMER` of the
    server location to `/STRING/BIDIRECTIONAL` and checks both directions.
    - Covers the `DATA_STRING` acceptance end to end.
- `tests/src/serverTestServerPropertyMissing-exception.cpp` (new), with
  `tests/serverTestServerPropertyMissing-exception.conf` and
  `tests/serverTestServerPropertyMissing-exception-DoocsVariableConfig.xml`
  (new)
  - `startupFailure`: Maps a missing server-location property and checks that
    server start-up throws `logic_error` naming location, property and reason.
    - Covers the missing-property start-up path through
      `DoocsAdapter::postInitEpilog()`; follows the pattern of
      `serverTestSpectrumBuffer-exception.cpp`.
- `tests/src/serverTestServerPropertyType-exception.cpp` (new), with
  `tests/serverTestServerPropertyType-exception.conf` and
  `tests/serverTestServerPropertyType-exception-DoocsVariableConfig.xml` (new)
  - `startupFailure`: Maps an existing server-location property with a wrong
    data type and checks that server start-up throws `logic_error` naming
    location, property and reason.
    - Covers the type-mismatch start-up path through
      `DoocsAdapter::postInitEpilog()`.
- `tests/src/testVariableMapper.cpp` (modified)
  - `testServerLocationPropertyConfig`: Parses fixtures
    `variableTreeXml/serverLocationProperty.xml` and
    `variableTreeXml/serverLocationPropertyDefault.xml`; checks the `._SVR`
    location and property descriptions, the configured poll period and the
    default 100 ms after a prior configured parse.
    - Covers `VariableMapper` and the XML syntax; `clear()` resets the period so
      the default check is independent of test order; CMake picks up the new
      test sources with its `aux_source_directory`/`add_test` loop.
  - `testInvalidPollPeriod`: Checks zero, negative and non-numeric/fractional
    values in `variableTreeXml/intentionallyBroken/` throw
    `std::invalid_argument`.
    - Covers poll period validation.
  - `testInvalidServerLocationEntry`: Checks that a relative source, `<import>`,
    `<set_error>` and a `code` attribute under `._SVR` throw
    `std::invalid_argument` (fixtures in
    `tests/variableTreeXml/intentionallyBroken/`).
    - Covers the `._SVR` entry restrictions.

### Alternatives considered

- Root-level `<server_property location="..." name="..." source="..."/>`:
  Duplicates the property mapping syntax instead of reusing normal `<location>`
  and `<property>` entries; the server location is still a DOOCS location.
- Replacing the existing property with a forwarding wrapper to intercept DOOCS
  writes: Breaks the original property's location link and its persistence,
  publication and history behaviour; polling keeps the existing property
  untouched.
- Polling from the DOOCS server refresh hook: Runs at `SVR.RATE`, the server's
  own refresh period (1 s in llrfctrl), too slow and coupled to the server
  update period.
- Rejecting a process variable mapped both to a server-location property and
  another DOOCS property: Existing multi-mapping handling and the existing
  multiple-writable-property rejection cover this pair like any other pair of
  DOOCS properties; no additional rule is needed.
