# CR-002: Map server-location properties to process variables

- Synopsis: Behaviour change: the DOOCS adapter binds existing properties of the
  DOOCS server location to process variables in both directions instead of
  creating new properties. A mapping location named `._SVR` marks the server
  location.

- Baseline: 0d114cda85ba430ce5973dd3e488d5cbcf2b60ef

- Status: IN PROGRESS

## Requirements

The mapping XML can bind process variables to properties that already exist on
the DOOCS server location.

- A `<location name="._SVR">` entry in the mapping XML denotes the existing DOOCS
  server location, the `EqFctSvr` whose name ends in `._SVR`, not a location
  created by the adapter.
  - `._SVR` omits the server-name prefix.
  - Properties inside it are ordinary mapping entries (`property`,
    `D_spectrum`, `D_array`, `D_xy`, `D_ifff`, `D_iiii`, `D_imagec`) with the
    adapter's existing attribute and type support.
  - Process variable sources must be absolute paths, because `._SVR` is not a
    process-variable location name.
- The adapter verifies each mapped property against the existing
  server-location property:
  - the property must exist under the mapped name;
  - the existing property's DOOCS data type must match the type the mapping
    entry describes.
  - A missing property or type mismatch fails server start-up with a
    `logic_error` naming location, property and reason.
- The adapter never creates, removes or changes an existing server-location
  property. Its access mode, metadata, persistence and publication remain those
  of the existing property.
- The binding synchronises the property and the mapped process variables:
  - At start-up, before the application starts, the property's current value is
    written into a writable process variable.
  - A change written through DOOCS updates the process variable with a new
    version number.
  - A process variable change updates the property through its normal DOOCS
    `set()`, so persistence, publication and other subscribers see it.
  - Direction follows the process variable direction and the existing property
    access mode: a read-only property is not written; a non-writable process
    variable is not written.
- Changes made through DOOCS are detected by polling each bound property under
  its location lock. The poll period is the global mapping option
  `server_property_poll_period` in milliseconds, default 100.
- A process variable mapped to a server-location property must not be mapped to
  another DOOCS property; such a mapping fails start-up with a `logic_error`.

## Specifications

### VariableMapper (modified)

Location: include/VariableMapper.h (modified), src/VariableMapper.cc (modified),
xmlschema/doocs_variable_tree.xsd (modified)

- `std::chrono::milliseconds getServerPropertyPollPeriod() const` (new): Returns
  the global poll period, default 100 ms.
- `prepareOutput(...)` (changed): Parses the root-level
  `<server_property_poll_period>` element (integer milliseconds) into the poll
  period; a non-integer or non-positive value throws `std::invalid_argument`.
- `doocs_variable_tree.xsd` (changed): Allows the root-level
  `server_property_poll_period` element with a positive integer value.
- A location named `._SVR` is parsed as a normal location; its property
  descriptions carry `location = "._SVR"`.

### ServerPropertyBinding (new)

Location: include/ServerPropertyBinding.h (new), src/ServerPropertyBinding.cc
(new)

- Binds one existing server-location property to the process variable or
  variables of one `PropertyDescription`.
- `ServerPropertyBinding(doocs::Property& property,
  std::shared_ptr<PropertyDescription> const& description,
  DoocsUpdater& updater)` (new):
  - Verifies the property name and DOOCS data type against the description
    using the same type mapping as `DoocsPVFactory`; throws
    `ChimeraTK::logic_error` on mismatch.
  - Exchanges data only through the generic DOOCS `Property::get()` and
    `Property::set()` interface with `EqData`; no concrete DOOCS property class
    is inspected. Supports the property types and data types supported by
    `DoocsPVFactory`.
  - Obtains the process variable or variables through `DoocsUpdater`, registers
    updater callbacks for the process-variable-to-property direction when the
    property is writable, and copies the property value into writable process
    variables.
- `void poll()` (new): Reads the property under its location lock through
  `get()`, compares the data with the last known value and writes changed values
  to the mapped process variables with a new version number derived from the
  property timestamp.
- `void updateProperty()` (new): Converts the current process variable value or
  values to an `EqData` of the property's type and calls `Property::set()` under
  the location lock; records the written value as last known to avoid an echo on
  the next poll.

### ServerLocationBinding (new)

Location: include/ServerLocationBinding.h (new), src/ServerLocationBinding.cc
(new)

- Owns all server-property bindings of the `._SVR` location and the polling
  thread.
- `ServerLocationBinding(EqFct& serverLocation,
  std::list<std::shared_ptr<PropertyDescription>> const& descriptions,
  DoocsUpdater& updater)` (new):
  - Resolves each description to its existing property on `serverLocation` and
    creates a `ServerPropertyBinding`; throws `logic_error` if a property is
    missing or mismatched.
  - Rejects a process variable that is also mapped to another DOOCS property.
- `void start(std::chrono::milliseconds period)` (new): Starts one background
  thread that calls `poll()` on all bindings every period.
- `void stop()` (new): Stops and joins the polling thread.
- `void poll()` (new): Polls all bindings; also callable directly by tests.

### DoocsAdapter (modified)

Location: include/DoocsAdapter.h (modified), src/DoocsAdapter.cc (modified)

- `postInitEpilog()` (changed): Skips `._SVR` in automatic location creation,
  resolves the DOOCS server location, creates the `ServerLocationBinding` for
  its descriptions before uninitialised variables are written, and starts its
  polling thread with the configured period after application and updater start.
- `eqCancel()` (changed): Stops the server-location binding poller.
- `std::unique_ptr<ServerLocationBinding> _serverLocationBinding` (new): Owns the
  server-location binding and is destroyed after stopping its thread.

## Test plan

- `tests/src/testServerPropertyBinding.cpp` (new)
  - `startupAndDirections`: Binds existing scalar properties of different types
    (double, int, string) to process variables and checks the start-up copy, the
    process-variable-to-property direction, the property-to-variable direction
    through `poll()`, and that a read-only property is never written.
    - Covers `ServerPropertyBinding` and `ServerLocationBinding` type-generic
      data exchange and the direction rules.
  - `typeAndNameMismatch`: Checks that a missing property and a wrong DOOCS data
    type each throw `logic_error`.
    - Covers the verification requirements.
- `tests/src/serverTestServerLocationProperty.cpp` (new), with
  `tests/serverTestServerLocationProperty.conf` (new) and
  `tests/serverTestServerLocationProperty-DoocsVariableConfig.xml` (new)
  - `serverLocationBinding`: Maps `T_ZERO` to `/DOUBLE/BIDIRECTIONAL` inside
    `<location name="._SVR">` with a non-default configured `T_ZERO`; checks that
    start-up copies it to the application, a DOOCS write reaches the application
    through a short configured poll period, and an application write reaches
    `//<name>._SVR/T_ZERO`.
    - Covers the wiring in `DoocsAdapter`, polling and the XML configuration.
  - `otherPropertyType`: Maps a second server-location property of another type,
    for example the string `SVR.PROGRAMMER`, and checks both directions.
    - Covers type independence end to end.
- `tests/src/testVariableMapper.cpp` (modified)
  - `testServerLocationPropertyConfig`: Parses `<location name="._SVR">` with a
    property and `server_property_poll_period`; checks the location and property
    descriptions and the configured and default poll period.
    - Covers `VariableMapper` and the XML syntax.
  - `testInvalidPollPeriod`: Checks that zero and non-numeric values throw
    `std::invalid_argument`.
    - Covers poll period validation.

### Alternatives considered

- Root-level `<server_property location="..." name="..." source="..."/>`: Duplicates
  the property mapping syntax instead of reusing normal `<location>` and
  `<property>` entries; the server location is still a DOOCS location.
- Replacing the existing property with a forwarding wrapper to intercept DOOCS
  writes: Breaks the original property's location link and its persistence,
  publication and history behaviour; polling keeps the existing property
  untouched.
- Polling from the DOOCS server refresh hook: Runs at `SVR.RATE` (1 s in
  llrfctrl), too slow and coupled to the server update period.
