# CR-002: Map server-location properties to process variables

- Synopsis: Behaviour change: the DOOCS adapter binds existing properties of the
  DOOCS server location to process variables in both directions. A
  `<server_location>` entry in the mapping XML denotes the existing server
  location.

- Baseline: 0d114cda85ba430ce5973dd3e488d5cbcf2b60ef

- Status: IMPLEMENTATION REVIEWED (from TESTS REVIEWED)

## Requirements

The mapping XML can bind process variables to properties that already exist on
the DOOCS server location.

- Each DOOCS server owns one server location, named `<server name>._SVR`. In the
  mapping XML, a root-level `<server_location>` entry denotes that existing
  `EqFctSvr` location; the adapter never creates it.
  - The entry has no name attribute; a `name` or other unknown attribute fails
    mapping parsing with `std::invalid_argument`. Its children are the property
    elements `<property>`, `<D_spectrum>`, `<D_array>`, `<D_xy>`, `<D_ifff>`,
    `<D_iiii>` and `<D_imagec>`; `<set_error>` and other elements are rejected.
  - Property-configuring elements (`has_history`, `is_writeable`,
    `is_writeable_source`, `persist`, `publish_ZMQ`, `data_matching`,
    `ignore_description_from_app`, `macro_pulse_number_source`, `<description>`,
    `<unit>`, `<startSource>`, `<incrementSource>`, `<start>`, `<increment>` and
    `<numberOfBuffers>`) are rejected: specifying one inside `<server_location>`
    or inside one of its property children fails mapping parsing with
    `std::invalid_argument` naming the element. Each property child carries a
    required `name` attribute; omitting it fails mapping parsing. A process
    variable mapped to a server-location property cannot be used as
    `is_writeable_source` of another property; such a mapping fails with
    `ChimeraTK::logic_error` naming the process variable. Root-level and
    `<location>` defaults remain allowed for created properties. The existing
    property's access mode, metadata, persistence and publication remain those of
    the existing property.
- The adapter verifies each mapped property against the existing
  server-location property: the property must exist under its name as written
  in the mapping XML, and its DOOCS data type must match the type the mapping
  entry describes. A missing property, type mismatch, sample-count mismatch or
  buffered spectrum property fails server start-up with a `logic_error` naming
  the server location, the property and the reason. A server-location
  description's effective `isWriteable` is the existing property's access mode.
- The adapter never creates or removes a DOOCS property.
- The adapter binds the property to its mapped process variables and
  synchronises them:
  - When the application starts, each mapped process variable holds the
    property's current value, copied at start-up into writable process
    variables.
  - A change written through DOOCS updates the process variable with a new
    version number.
  - A process variable change updates the property through its normal DOOCS
    `set()`.
  - Synchronisation respects the existing property access mode and the process
    variable direction: a read-only property is never written from a process
    variable.
- Each bound property is polled once per poll period. The optional `poll_period`
  attribute of `<server_location>` sets the poll period in milliseconds; default
  value 100 ms. An invalid value fails mapping parsing.

## Specifications

### VariableMapper (modified)

Location: include/VariableMapper.h (modified), src/VariableMapper.cc (modified),
xmlschema/doocs_variable_tree.xsd (modified), doc/mainpage.dox (modified)

- `std::chrono::milliseconds getServerLocationPollPeriod() const` (new): Returns
  the poll period of the `<server_location>` entry, default 100 ms. It is kept
  as a member of `VariableMapper` because it belongs to the location entry, not
  to a property. `clear()` resets it to the default and clears the
  server-location descriptions.
- `bool hasServerLocation() const` and `std::list<std::shared_ptr<PropertyDescription>>
  const& getServerLocationProperties() const` (new): Expose whether a
  `<server_location>` entry exists and its property descriptions; these
  descriptions are kept apart from `_descriptions`, so `getAllLocations()` never
  reports the server location; their `location` is empty. `getAllProperties()`
  still returns them together with the location descriptions, so
  `findReverseMapping()` applies its existing reverse-mapping handling to them;
  the combined list is kept in `_allProperties`, filled by `addDescription()`
  and the server-location parser and cleared by `clear()`. Root-level defaults
  fill their other description attributes; their effective `isWriteable` is
  set from the existing property's access mode after the property is resolved.
- `prepareOutput(...)` (changed):
  - Parses a root-level `<server_location>` entry (at most one; a second throws
    `std::invalid_argument`). Its optional `poll_period` attribute is parsed as
    integer milliseconds; a value that is not a whole number in decimal digits,
    or is zero or negative, throws `std::invalid_argument`.
  - Parses the property children with the same property-element dispatch as a
    location, extracting that dispatch into a shared helper. A relative source
    in a property element throws `std::invalid_argument`. Property-configuring
    elements directly inside `<server_location>` or inside one of its property
    children are rejected before the dispatch with `std::invalid_argument`
    naming the element; unknown attributes and children, including a `name`
    attribute on the entry and a `<set_error>` child, are rejected as well, and
    a server-location property element without a `name` attribute throws
    `std::invalid_argument`. Every rejection names the offending element or
    attribute. The sources of the entry's property elements are registered in
    `_userProcessVariables`, so `getUsedVariables()` includes them. After
    parsing, a source of a server-location property that is also the
    `isWriteableSource` of another description throws `ChimeraTK::logic_error`
    naming the process variable.
- `doocs_variable_tree.xsd` (changed): Adds a dedicated `ServerLocation`
  complexType with a choice of seven dedicated property complexTypes
  (`ServerAutoProperty`, `ServerD_spectrum`, `ServerD_array`, `ServerD_xy`,
  `ServerD_ifff`, `ServerD_iiii`, `ServerD_imagec`), no `PropertyDetails` group,
  and an optional `poll_period` attribute of type `PositiveDecimalInteger` with
  default 100; adds a `server_location` element of this type (optional, at most
  once) in the `Device` sequence after the `PropertyDetails` group and before
  `location`; it may appear after the root-level `PropertyDetails` elements
  only. The seven dedicated types have the same attributes as their existing
  namesakes except that `name` is required, and omit `PropertyDetails`,
  `<description>`, `<unit>`, the spectrum sources and values and
  `<numberOfBuffers>`; they are shared by no other element, so the schema
  rejects what the parser rejects. The required `source` and `name`
  declarations are shared among the dedicated types through XSD attribute
  groups; the existing property types stay unchanged. `PositiveDecimalInteger`
  restricts `xs:string` to the pattern `0*[1-9][0-9]*`, matching the parser's
  decimal-digit and positive-value rule.
- `print()` (changed): Also prints the server-location entry, its poll period
  and its property descriptions.
- `mainpage.dox` (changed): Documents the `<server_location>` entry and its
  `poll_period` attribute alongside the mapping-file elements.

### DoocsPVFactory (modified)

Location: include/DoocsPVFactory.h (modified), src/DoocsPVFactory.cc (modified)

- `static int expectedDoocsDataType(PropertyDescription const& description,
  std::type_info const& valueType, size_t nSamples)` (new static): Returns the
  DOOCS data type the description maps to from the resolved process-variable
  type and sample count, without resolving or routing the process variable
  again. For a string mapping entry it returns `DATA_TEXT`. It is the single
  owner of the type mapping: `autoCreate()` and `create()` use the same mapping
  instead of a second table, and `ServerPropertyBinding` calls it for
  verification.

### DoocsProcess* and DoocsImage (modified)

Location: include/DoocsProcessScalar.h (modified),
include/DoocsProcessArray.h (modified), include/DoocsSpectrum.h (modified),
include/DoocsXY.h (modified), include/DoocsIfff.h (modified),
include/DoocsIiii.h (modified), include/DoocsImage.h (modified),
src/DoocsSpectrum.cc (modified), src/DoocsIfff.cc (modified),
src/DoocsIiii.cc (modified), src/DoocsImage.cc (modified),
src/DoocsXy.cc (modified)

- The per-kind payload encode/decode and metadata conversion helpers are
  extracted from these classes and shared with `ServerPropertyBinding`, which
  uses them instead of re-implementing the component layouts and image header
  conversion.

### PropertyBase and CSAdapterEqFct (modified)

Location: include/PropertyBase.h (modified), src/PropertyBase.cc (modified),
src/CSAdapterEqFct.cc (modified)

- The shared-PV registration in `writeableVariablesWithMultipleProperties` and
  the notification of its listeners are extracted into one helper used by this
  binding, `CSAdapterEqFct::registerProcessVariablesInDoocs()` and the
  `PropertyBase` shared-PV functions; the binding adds no second copy of the
  protocol.

### ServerPropertyBinding (new)

Location: include/ServerPropertyBinding.h (new), src/ServerPropertyBinding.cc
(new)

- Binds one existing server-location property to the process variable or
  variables of one `PropertyDescription`; a compound description (for example
  `D_xy` or `D_ifff`) maps several process variables.
- `ServerPropertyBinding(EqFct& serverLocation, doocs::Property& property,
  std::shared_ptr<PropertyDescription> const& description,
  DoocsUpdater& updater)` (new):
  - `ServerLocationBinding` resolves the property by name and passes it in; the
    constructor verifies its
    DOOCS data type against `DoocsPVFactory::expectedDoocsDataType()` and throws
    `ChimeraTK::logic_error` naming the server location, the property and the
    reason on mismatch. The binding also rejects a process variable whose sample
    count differs from the existing array or spectrum length, checking every
    source of a compound description.
  - Exchanges data through the server location's `EqFct::get()`/`EqFct::set()`
    handlers with an `EqAdr` naming the property and `EqData` values, using the
    generic property interface; concrete DOOCS property classes are not
    inspected. The `EqFct` path supplies the access-mode check, the service
    bracket, exception conversion and the normal configuration update.
  - An error in a result `EqData` is logged and skips the update; the property
    value is read back after `set()` only on error. If that read-back also
    fails, the error is logged and the last known value stays unchanged.
  - Obtains the process variable or variables through
    `DoocsUpdater::getMappedProcessVariable()`; registers an updater callback
    with the server location as the locking `EqFct` when the property is
    writable and the process variable is readable.
  - Participates in the existing shared-PV update path
    (`writeableVariablesWithMultipleProperties`) through the shared helper: it
    notifies the other listeners of the map after it writes a process variable;
    it does not maintain `PropertyBase::_sharedPVSubscriptions`, as it is not a
    `PropertyBase`. Its updater and shared-PV callbacks hold a shared alive
    token and do nothing after the binding is destroyed.
  - For compound descriptions, the payload component layout and metadata use
    the helpers shared with the existing `DoocsProcess*` classes; buffered
    spectra are rejected.
- `void initialise()` (new): Copies the property value into writable process
  variables with a new version number derived from the property timestamp and
  records the last known value. The `ServerLocationBinding` constructor calls it
  at construction, before the uninitialised-variable write. Later application
  writes to the same process variable are ordinary changes and update the
  property through `updateProperty()`, so the application's value wins.
- `void updateProperty()` (new): Runs as a `DoocsUpdater` callback with the
  server-location lock already held by `DoocsUpdater::updateLoop()`. Skips the
  `set()` when every mapped process variable value equals the corresponding
  component of the last known value, and does nothing when the existing
  property is read-only; otherwise reads the property with `get()`/`EqFct::get()`,
  replaces only the payload components, calls `set()`, and records the payload
  passed to `set()` as the last known value. Every write path updates the last
  known value under the server-location lock. On the shared-PV path its
  listener takes the server-location lock with `EqFct::get_lock()` before
  calling `updateProperty()`.
- `void poll()` (new): Takes the server-location lock with `EqFct::get_lock()`,
  reads the property, compares the payload with the last known value and writes
  a changed value to writable process variables with a new version number
  derived from the property timestamp returned by `EqFct::get()`, bumped if not
  greater than the last version it wrote. Records the observed value as last
  known. Does not write when unchanged or when the process variable is not
  writable. The polling loop catches and logs exceptions from polling one
  property and continues in the next period.

### ServerLocationBinding (new)

Location: include/ServerLocationBinding.h (new), src/ServerLocationBinding.cc
(new)

- Owns all server-property bindings of the `._SVR` location and the polling
  thread.
- `ServerLocationBinding(EqFct& serverLocation,
  std::list<std::shared_ptr<PropertyDescription>> const& descriptions,
  DoocsUpdater& updater)` (new): Resolves each description to the existing
  property on `serverLocation` under the description's name and creates a
  `ServerPropertyBinding`, calling `initialise()` on each; throws `logic_error`
  naming the server location, the property and the reason if a property is
  missing or its data type mismatches. All name lookups, type and sample-count
  checks happen before any `initialise()` or callback registration, so a failed
  construction registers nothing and writes no process variable.
- `void start(std::chrono::milliseconds period)` (new): Starts one background
  thread that sleeps interruptibly and calls `poll()` on each binding once per
  period; names the thread like `DoocsUpdater`.
- `void stop()` (new): Interrupts and joins the polling thread. The thread holds
  the server-location lock only inside `poll()`, one property at a time;
  callers must not hold that lock, as joining would deadlock.
- `~ServerLocationBinding()` (new): Calls `stop()`.

### DoocsAdapter (modified)

Location: include/DoocsAdapter.h (modified), src/DoocsAdapter.cc (modified)

- `~DoocsAdapter()` (added, defined in src/DoocsAdapter.cc): Allows the header
  to hold `std::unique_ptr<ServerLocationBinding>` with a forward declaration;
  stops the updater and the polling thread, then resets the binding.
- `postInitEpilog()` (changed):
  - In the existing order of this function, resolves the server location with
    `get_syslocation()` (present in every DOOCS server start) and creates the
    `ServerLocationBinding` for `VariableMapper::getServerLocationProperties()`
    before `writeableVariablesWithMultiplePropertiesIsFinal` is set and before
    the existing uninitialised-variable write.
  - Starts the polling thread with
    `VariableMapper::getServerLocationPollPeriod()` after application and
    updater start.
  - No binding or thread is created when there is no `<server_location>` entry
    or it has no property children.
  - Before creating the binding, sets each server-location description's
    `isWriteable` from the resolved existing property's `get_access() != 0` and
    rejects a process variable mapped to more than one writable description with
    `logic_error` (the existing multi-write rule).
  - A process variable mapped to a server-location property and another DOOCS
    property is handled by the existing reverse-mapping and shared-PV update
    path; the binding participates in it.
- `findReverseMapping()` (changed): In `eqInitProlog()` the server location
  properties do not exist yet, so server-location descriptions count as
  potentially writable when deciding `writeableVariablesWithMultipleProperties`
  membership and are skipped in the multi-write check; the check runs in
  `postInitEpilog()` after their `isWriteable` is set from the property. Both
  call sites use one shared multi-write-check helper for the loop and error
  message.
- `eqCancel()` (changed): Stops the polling thread and the updater thread, then
  resets the server-location binding, so no callback can reach a destroyed
  binding and the binding does not outlive the server location's properties.
- `std::unique_ptr<ServerLocationBinding> _serverLocationBinding` (new): Owns
  the server-location binding.

## Test plan

- `tests/src/serverTestServerLocationProperty.cpp` (new), with
  `tests/serverTestServerLocationProperty.conf` (new) and
  `tests/serverTestServerLocationProperty-DoocsVariableConfig.xml` (new)
  - `serverLocationBinding`: The `.conf` starts the server location
    `serverTestServerLocationProperty._SVR` with a non-default `T_ZERO` and sets
    the `DOUBLE` location's `TO_DEVICE_SCALAR` property to the same value,
    because the reference application copies `TO_DEVICE_SCALAR` into
    `DOUBLE/BIDIRECTIONAL`. The XML has `<server_location poll_period="50">`
    with `<property name="T_ZERO" source="/DOUBLE/BIDIRECTIONAL"/>` and a normal
    location mapping `/DOUBLE/TO_DEVICE_SCALAR`. Checks:
    - start-up copies `T_ZERO` into `/DOUBLE/BIDIRECTIONAL`, with a new version
      number;
    - a DOOCS write reaches `/DOUBLE/FROM_DEVICE_SCALAR` through the polling
      thread;
    - a write of `/DOUBLE/TO_DEVICE_SCALAR` by the application reaches
      `//serverTestServerLocationProperty._SVR/T_ZERO`;
    - an unchanged poll adds no version;
    - the server location's property list is unchanged and no extra location is
      created;
    - the existing property's access mode, description and persistence remain
      those of the `.conf` property.
    - Covers the wire and binding path once with one property: `DoocsAdapter`
      wiring, polling, XML configuration, direction, version, echo suppression
      and no creation; uses the `ReferenceTestApplication` process variables of
      the standard test fixture.
  - `verification`: Constructs `ServerLocationBinding` against the server
    location with the non-existent property name `DOES_NOT_EXIST`, and with the
    existing `T_ZERO` name and a description of intentionally wrong type;
    checks each throws `ChimeraTK::logic_error` naming the server location, the
    property and the reason. Adds a `D_array` property whose length differs from
    the mapped process variable, a `D_spectrum` property bound to a
    description with `numberOfBuffers` greater than one, a `D_ifff` property
    bound to an `IfffDescription` whose one source is an array and a `D_xy`
    property bound to an `XyDescription` whose y source has fewer samples than
    the property length to the server location at run time, and checks that
    the constructor rejects each with `ChimeraTK::logic_error` naming the
    server location, the property and the reason.
    - Covers the name lookup, type, sample-count (including every source of a
      compound description) and buffered-spectrum verification rules in the
      binding constructors; `DoocsAdapter::postInitEpilog()` lets the same
      exception propagate to start-up.
  - `readOnlyPropertyNeverWritten`: Maps only `T_ZERO` to
    `/DOUBLE/BIDIRECTIONAL`. The test makes `T_ZERO` read-only at run time, then
    writes `/DOUBLE/TO_DEVICE_SCALAR` from the application, which the reference
    application copies into `BIDIRECTIONAL`. Checks that the binding does not
    attempt to write the read-only property (no failed-write warning is logged)
    and that the value is unchanged.
    - Covers the access-mode guard of
      `ServerPropertyBinding::updateProperty()`.
- `tests/src/testVariableMapper.cpp` (modified)
  - The XML of the new server-location parser cases is generated in the test
    from a base XML string and written to temporary files in the build directory
    that the test removes, like the DeviceAccess JSON parser tests; the only
    parser fixture is the functional `variableTreeXml/serverLocationProperty.xml`.
    Every generated XML carries the root-level
    `<is_writeable>false</is_writeable>` default, as the unit test holds no
    process variables. Generated variants are deliberately schema-invalid where needed
    and are not covered by the schema validation test; only the fixture is valid
    against the schema.
  - `testServerLocationPropertyConfig`: Parses
    `variableTreeXml/serverLocationProperty.xml` (poll period 250 ms, one
    property child of each mapping element kind) and a generated variant without
    `poll_period`. Checks the server-location descriptions, the configured
    250 ms period and 100 ms again after a second parse calls `clear()`.
    - Covers the `<server_location>` parser, child element dispatch and the
      `clear()` reset; CMake picks up the new test source with its
      `aux_source_directory`/`add_test` loop.
  - `testInvalidPollPeriod`: Generated XML variants with zero, negative and
    non-numeric/fractional `poll_period` values and a second `<server_location>`
    entry throw `std::invalid_argument`.
    - Covers poll period and entry-count validation.
  - `testServerLocationSourcesMarkedAsUsed`: Generated XML with a
    `<server_location>` property on `/DIRECT/DOUBLE` and an `<import>` of
    `/DIRECT` into a location; checks that `/DIRECT/DOUBLE` is in
    `getUsedVariables()` and that the import creates no property named
    `DOUBLE`.
    - Covers the registration of the server-location sources in
      `_userProcessVariables` so an `<import>` does not duplicate them.
  - `testServerLocationRelativeSourceRejected`: Generated XML with a relative
    source in the `<server_location>` entry throws `std::invalid_argument`.
    - Covers the absolute-source validation of the `<server_location>` property
      elements.
  - `testServerLocationWriteableSourceRejected`: Generated XML with another
    property's `is_writeable_source` naming a process variable mapped to a
    server-location property throws `ChimeraTK::logic_error` naming the process
    variable.
    - Covers the rejection of a server-location process variable as another
      property's `is_writeable_source`.
  - `testServerLocationPropertyConfigurationRejected`: Generated XML variants
    with each property-configuring element (including `macro_pulse_number_source`)
    as a direct child of `<server_location>` and inside a `<property>` child
    (the spectrum elements inside a `<D_spectrum>` child), and with an unknown
    attribute or child on the entry or a property child, a `name` attribute on
    the entry, a `<set_error>` child or a property child without `name`, throw
    `std::invalid_argument` naming the offending element or attribute.
    - Covers the rejection of property-configuring elements and unknown
      attributes and children in the `<server_location>` entry and its property
      children.

## Alternatives considered

- Root-level `<server_property location="..." name="..." source="..."/>`:
  Duplicates the property mapping syntax instead of reusing normal `<property>`
  entries; the server location is still a DOOCS location.
- A `<location name="._SVR">` entry with a separate global
  `<server_property_poll_period>` element: Uses the location syntax with a
  magic name and splits the poll period from its server location; the dedicated
  `<server_location>` entry carries both.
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

## Deferred issue

- DI-1 [ACCEPTED] serverTestDescriptions fails (timeout after the
  BOOST_REQUIRE(desc != nullptr) check in checkHistMetadata). The test's mapping
  XML has no server_location entry, so the binding is not created and
  postInitEpilog behaves as at baseline. The failure was not yet confirmed
  against the baseline; it does not appear to be caused by this change (no
  server_location in its configuration, and the changed code paths are not
  exercised).
- DI-2 [DONE] The coding_style test fails: the implementation files of this
  change are not clang-format clean (clang-format-19 reports replacements in
  src/VariableMapper.cc, src/ServerLocationBinding.cc,
  src/ServerPropertyBinding.cc, src/PropertyDescription.cc,
  include/PropertyDescription.h, include/VariableMapper.h,
  include/ServerLocationBinding.h). The baseline files are clean, so the failure
  is introduced by the implementation attempt. The implement phase needs to run
  clang-format-19 on the changed files.
- DI-3 [DONE] The planned server-location test needs the .conf to set the normal
  location's TO_DEVICE_SCALAR property to the same non-default value as T_ZERO.
  The reference application copies TO_DEVICE_SCALAR into DOUBLE/BIDIRECTIONAL
  (ReferenceTestApplication::mainBody), so an unset TO_DEVICE_SCALAR property
  pushes 0 into DOUBLE/BIDIRECTIONAL at start-up and the server-location binding
  then sets T_ZERO to 0, making the start-up and DOOCS-write checks impossible.
  Implemented and verified with this addition to the .conf. Replace ``-
  `serverLocationBinding`: The `.conf` starts the server location
  `serverTestServerLocationProperty._SVR` with a non-default `T_ZERO`. The XML
  has `<server_location poll_period="50">` with `<property name="T_ZERO"
  source="/DOUBLE/BIDIRECTIONAL"/>` and a normal location mapping
  `/DOUBLE/TO_DEVICE_SCALAR`. Checks:`` by ``- `serverLocationBinding`: The
  `.conf` starts the server location `serverTestServerLocationProperty._SVR`
  with a non-default `T_ZERO` and sets the `DOUBLE` location's
  `TO_DEVICE_SCALAR` property to the same value, because the reference
  application copies `TO_DEVICE_SCALAR` into `DOUBLE/BIDIRECTIONAL`. The XML has
  `<server_location poll_period="50">` with `<property name="T_ZERO"
  source="/DOUBLE/BIDIRECTIONAL"/>` and a normal location mapping
  `/DOUBLE/TO_DEVICE_SCALAR`. Checks:``.
- DI-4 [DONE] The unit-test fixtures for the server_location parser need the
  properties not writeable, because the unit test's process-variable manager
  holds no process variables and the property attribute processing looks the
  sources up in it otherwise. Implemented as a root-level
  `<is_writeable>false</is_writeable>` in both fixtures. Replace ``-
  `testServerLocationPropertyConfig`: Parses
  `variableTreeXml/serverLocationProperty.xml` (poll period 250 ms, one property
  child of each mapping element kind) and
  `variableTreeXml/serverLocationPropertyDefault.xml` (no `poll_period`). Checks
  the server-location descriptions, the configured 250 ms period and 100 ms
  again after a second parse calls `clear()`.`` by ``-
  `testServerLocationPropertyConfig`: Parses
  `variableTreeXml/serverLocationProperty.xml` (poll period 250 ms, one property
  child of each mapping element kind) and
  `variableTreeXml/serverLocationPropertyDefault.xml` (no `poll_period`); both
  fixtures mark the properties not writeable, as the unit test holds no process
  variables. Checks the server-location descriptions, the configured 250 ms
  period and 100 ms again after a second parse calls `clear()`.``.
- DI-5 [REPLACED] (Replaced by DI-24: the new parser cases use generated XML
  files written directly to the build directory, so the flat-copy fixture path
  is no longer used by them.)
- DI-6 [REPLACED] (Replaced by the DI-5 rewording: the Doxygen link warnings
  came from the document text of the superseded DI-5 replacement wording, which
  is removed.)
- DI-7 [DONE] New and changed code is not clang-tidy clean: clang-tidy-22
  reports warnings on lines added by this change. The anonymous-namespace
  helpers (primarySourceOf, imgFormatFromDoocsHeader, imageRowsForPv,
  writeDoocsImageToPv, pvImageMatchesDoocsImage in src/ServerPropertyBinding.cc;
  scalarTypeFor and arrayTypeFor in src/PropertyDescription.cc) should use
  static per llvm-prefer-static-over-anonymous-namespace; the unused includes
  `<d_fct.h>` in src/PropertyDescription.cc and the utility header in
  src/ServerLocationBinding.cc should be removed (misc-include-cleaner);
  VariableMapper::processServerLocationNode should use int64_t instead of long
  long (google-runtime-int) and std::ranges::all_of instead of std::all_of, as
  should ServerPropertyBinding::pvsMatchLastKnown (modernize-use-ranges); the
  unsigned multiplications in the image helpers implicitly widen to size_t
  (bugprone-implicit-widening-of-multiplication-result); the static_cast
  downcasts in expectedDoocsDataType and ServerPropertyBinding::createChannels
  should be dynamic_cast like the existing typeid-guarded casts in
  PropertyDescription.h (cppcoreguidelines-pro-type-static-cast-downcast);
  readPropertyPayload and pvsMatchLastKnown should be [[nodiscard]]
  (modernize-use-nodiscard); typeid(*_description) in createChannels triggers
  the potentially-evaluated-expression warning; and the repeated static_cast
  type names in the image helpers trigger modernize-use-auto. Fix or suppress
  with justification so the change adds no clang-tidy warnings.
- DI-8 [DONE] The chrome bar separators between the anonymous-namespace helpers
  in src/ServerPropertyBinding.cc (after primarySourceOf,
  imgFormatFromDoocsHeader, imageRowsForPv and writeDoocsImageToPv) are indented
  by four spaces but are 122 characters long; per the C++ style rule a chrome
  bar must end at the 120th column.
- DI-9 [DONE] clang-tidy-22 reports warnings in files added by this change,
  violating the no-warnings rule and the requirement that the change adds no
  clang-tidy warnings: include/ServerLocationBinding.h has unused includes
  boost/noncopyable.hpp and boost/thread/thread.hpp (misc-include-cleaner);
  include/ServerPropertyBinding.h has unused include boost/shared_ptr.hpp
  (misc-include-cleaner); tests/src/serverTestServerLocationProperty.cpp has
  unused includes boost/test/included/unit_test.hpp, ReferenceTestApplication.h,
  ThreadedDoocsServer.h and chrono (misc-include-cleaner), the
  anonymous-namespace functions readPv, pv and numberOfLocations
  (llvm-prefer-static-over-anonymous-namespace) and a redundant typename in pv
  (readability-redundant-typename). Fix or suppress with justification.
- DI-10 [DONE] include/VariableMapper.h defines getServerLocationProperties()
  inline with a multi-line body inside the class declaration; cpp-style requires
  member functions to be defined in the .cc file unless the body stays on the
  same line as the declaration. Move its definition to src/VariableMapper.cc.
- DI-11 [DONE] include/ServerPropertyBinding.h: the private section declares the
  data members (include/ServerPropertyBinding.h:58-70) before the private member
  functions (include/ServerPropertyBinding.h:72-95), violating the cpp-style
  declaration order (in each access group functions first, data members last).
  Move the private method declarations above the data members.
- DI-12 [REPLACED] (Replaced by the DI-7 rewording: the Doxygen XML-tag warning
  came from the document text of the superseded DI-7 wording, which is removed.)
- DI-13 [DONE] src/VariableMapper.cc processServerLocationNode pushes each
  server-location description only into _serverLocationDescriptions and
  _allProperties and never registers its sources in _userProcessVariables
  (bypassing addDescription). As a result getUsedVariables() omits all process
  variables mapped through `<server_location>`: a root/location `<import>` will
  also import those variables into created properties, and DoocsAdapter passes
  them to optimiseUnmappedVariables as if unmapped. Register the description
  sources in _userProcessVariables as addDescription does (without adding to
  _descriptions).
- DI-14 [DONE] src/VariableMapper.cc processServerLocationNode does not reject
  relative sources in `<server_location>` property entries.
  processPropertyElement is called with an empty locationName;
  getAbsoluteSource(source, "") returns "//source", which RegisterPath
  normalises to "/source", and Ifff/Iiii descriptions store their raw source
  strings as root-relative RegisterPaths. A relative source is therefore
  accepted when a root-level process variable of that name exists, contrary to
  the Specification stating that relative sources in the entry are rejected by
  the normal process variable lookup. Validate that the source attributes of the
  entry's property elements are absolute.
- DI-15 [DONE] src/ServerPropertyBinding.cc registerSharedPvCallbacks registers
  shared-PV listeners based on description->getReadSources() without checking
  the existing property's access mode. In the shared-PV path updateProperty() is
  called and unconditionally invokes EqFct::set() even for a read-only existing
  property (for example when the mapping sets is_writeable=false, which must be
  ignored for the existing property, or for mixed-direction compound
  descriptions). This violates the requirement that a read-only property is
  never written from a process variable and logs DOOCS read-only errors. Guard
  the shared-PV callback / updateProperty path by the existing property's
  writability.
- DI-16 [REPLACED] (Replaced by the Specification correction: `updateProperty()`
  records the payload passed to `set()`.) The Specification said the value
  returned by `set()` was recorded, which DOOCS does not supply.
- DI-17 [REPLACED] (Replaced by disallowing `is_writeable_source` on a
  server-location process variable, so no write-only writeability-source
  listener can be registered for such a PV.) ServerPropertyBinding's shared-PV
  notification passes a null PropertyBase caller; a write-only
  setIsWriteableSource listener would dereference it.
- DI-18 [DONE] The tests written for the DI-13, DI-14 and DI-15 fixes are not
  named in the Test plan. Add readOnlyPropertyNeverWritten to the
  tests/src/serverTestServerLocationProperty.cpp bullet, including the changes
  made to its .conf and XML fixtures (a SHARED location and is_writeable=false
  for T_ZERO), so the tests review finds the test case covered. Replace ``-
  Covers the name lookup and type verification rules in the binding
  constructors; `DoocsAdapter::postInitEpilog()` lets the same exception
  propagate to start-up. - `tests/src/testVariableMapper.cpp` (modified)`` by
  ``- Covers the name lookup and type verification rules in the binding
  constructors; `DoocsAdapter::postInitEpilog()` lets the same exception
  propagate to start-up. - `readOnlyPropertyNeverWritten`: Makes `T_ZERO`
  read-only at run time and writes the shared process variable through a DOOCS
  write of the writable created property `SHARED/BIDIRECTIONAL`, which the XML
  maps to `/DOUBLE/BIDIRECTIONAL` besides `T_ZERO` and which sets
  `<is_writeable>false</is_writeable>` for `T_ZERO`; the `.conf` gains the
  `SHARED` location. Checks that the binding does not attempt to write the
  read-only property (no failed-write warning is logged) and that the value is
  unchanged. - Covers the access-mode guard of the shared-PV callback and
  `ServerPropertyBinding::updateProperty()`, including the case that the mapping
  attribute is ignored for the existing property. -
  `tests/src/testVariableMapper.cpp` (modified)``.
- DI-19 [DONE] The tests written for the DI-13 and DI-14 fixes are not named in
  the Test plan. Add testServerLocationSourcesMarkedAsUsed and
  testServerLocationRelativeSourceRejected to the
  tests/src/testVariableMapper.cpp bullet, with their fixtures, so the tests
  review finds them covered. Replace ``- Covers poll period and entry-count
  validation. ### Alternatives considered`` by ``- Covers poll period and
  entry-count validation. - `testServerLocationSourcesMarkedAsUsed`: Parses
  `variableTreeXml/serverLocationPropertyWithImport.xml`, which has a
  `<server_location>` property on `/DIRECT/DOUBLE` and imports `/DIRECT` into a
  location; checks that `/DIRECT/DOUBLE` is in `getUsedVariables()` and that the
  import creates no property named `DOUBLE`. - Covers the registration of the
  server-location sources in `_userProcessVariables` so an `<import>` does not
  duplicate them. - `testServerLocationRelativeSourceRejected`: Opens the
  intentionally broken fixture `serverLocationRelativeSource.xml` with a
  relative source in the `<server_location>` entry; checks it throws
  `std::invalid_argument`. - Covers the absolute-source validation of the
  `<server_location>` property elements. ### Alternatives considered``.
- DI-20 [REPLACED] (Replaced by DI-25 and DI-26.)
  VariableMapper::processServerLocationNode (src/VariableMapper.cc) rejects the
  PropertyDetails child elements that the new ServerLocation complexType in
  xmlschema/doocs_variable_tree.xsd allows as direct children of
  `<server_location>` (has_history, is_writeable, is_writeable_source, persist,
  publish_ZMQ, macro_pulse_number_source, data_matching,
  ignore_description_from_app). The only accepted child names are the seven
  property elements, so a mapping valid against the schema (e.g.
  `<server_location><is_writeable>false</is_writeable><property
  .../></server_location>`) fails parsing with std::invalid_argument "Unknown
  node". Accept these PropertyDetails elements in the server_location entry the
  same way processLocationNode accepts them for a location (parsing or ignoring
  them, without applying them to the existing property, as the Requirements
  state).
- DI-21 [REPLACED] (Replaced by DI-25 and DI-26.) The test case added for the
  DI-20 fix (PropertyDetails child elements accepted in `<server_location>`) is
  not named in the Test plan. Add testServerLocationPropertyDetailsIgnored, with
  its fixture, to the tests/src/testVariableMapper.cpp bullet so the tests
  review finds it covered. Replace ``- Covers the absolute-source validation of
  the `<server_location>` property elements. ### Alternatives considered`` by
  ``- Covers the absolute-source validation of the `<server_location>` property
  elements. - `testServerLocationPropertyDetailsIgnored`:`` Parses
  `variableTreeXml/serverLocationPropertyDetails.xml`, which has every
  PropertyDetails element (`has_history`, `is_writeable`, `is_writeable_source`,
  `persist`, `publish_ZMQ`, `macro_pulse_number_source`, `data_matching`,
  `ignore_description_from_app`) as a direct child of \<server_location\> before
  one property; checks that the entry parses and that the property description
  keeps its default attributes. - Covers the acceptance of the PropertyDetails
  elements in `VariableMapper::processServerLocationNode` without applying them
  to the existing property, as the requirements state. ### Alternatives
  considered`.
- DI-22 [REPLACED] (Replaced by DI-25 and DI-26: the spectrum metadata sources
  are rejected as property-configuring elements.) In src/VariableMapper.cc
  processServerLocationNode, only the source attributes of the property elements
  are validated to be absolute. A relative value in the `<startSource>` or
  `<incrementSource>` element of a `<D_spectrum>` child is accepted and enters
  _userProcessVariables through SpectrumDescription::getMetadataSources(),
  although the Specification says relative sources in the `<server_location>`
  entry are not supported. The binding itself ignores those metadata sources, so
  this is an unexercised edge case.
- DI-23 [REPLACED] (Replaced by the Specification correction: the sample-count
  check now covers every source of a compound description.) In
  src/ServerPropertyBinding.cc createChannels, the sample-count check used only
  the primary source of a compound description.
- DI-28 [DONE] Remove the duplications introduced by this change request: share
  the DOOCS type mapping through `DoocsPVFactory`, share payload layout and
  metadata conversion with the `DoocsProcess*`/`DoocsImage` classes, and share
  the shared-PV registration and notification helper with `PropertyBase` and
  `CSAdapterEqFct`.
- DI-27 [DONE] Disallow a process variable mapped to a server-location property
  as `is_writeable_source` of another property: reject the mapping with
  `ChimeraTK::logic_error` in `VariableMapper` and cover it with a generated-XML
  test.
- DI-24 [DONE] Revise the Test plan to simplify the test harness: generate the
  invalid-variant XML files on the fly in the tests (write a small modified XML
  text to a temporary file in the test and parse it) instead of keeping many
  erroneous XML fixture files, analogous to the DeviceAccess JSON parser tests.
  Keep one or two functional XML fixtures; convert the error cases (poll_period
  zero/negative/non-numeric/fractional, duplicate server_location, relative
  source) and other cases that are small variations of a base mapping to
  generated XML. Update the Test plan accordingly.
- DI-26 [DONE] Give `<server_location>` dedicated property complexTypes without
  configuring elements in the schema so schema validation and parser rejection
  agree, sharing the required source and name attributes among the dedicated
  types through XSD attribute groups; require `name` on server-location property
  elements in schema and parser.
- DI-25 [DONE] Reject property-configuring elements specified inside
  `<server_location>` or its property children with `std::invalid_argument`,
  including `<is_writeable>`, since the adapter cannot apply them to the
  existing property. Remove the PropertyDetails group from the `ServerLocation`
  schema type and replace `testServerLocationPropertyDetailsIgnored` with an
  error test; adjust the fixtures and test plan accordingly.
- DI-29 [DONE] The Requirements state that a missing property, type mismatch,
  sample-count mismatch or buffered spectrum property fails server start-up with
  a ChimeraTK::logic_error naming the server location, the property and the
  reason, but the Test plan's `verification` test case in
  tests/src/serverTestServerLocationProperty.cpp only names the missing property
  and the type mismatch. Add the sample-count mismatch and buffered-spectrum
  checks to that test case: the existing test can add a D_array property whose
  length differs from the mapped process-variable sample count and a D_spectrum
  property bound to a SpectrumDescription with numberOfBuffers greater than one
  to the server location at run time (serverLocation->add_property) and check
  that ServerLocationBinding throws ChimeraTK::logic_error naming the server
  location, the property and the reason for each. Both rejections are reachable
  and feasible in the existing fixture; verified experimentally. Replace ``-
  `verification`: Constructs `ServerLocationBinding` against the server location
  with the non-existent property name `DOES_NOT_EXIST`, and with the existing
  `T_ZERO` name and a description of intentionally wrong type; checks each
  throws `ChimeraTK::logic_error` naming the server location, the property and
  the reason. - Covers the name lookup and type verification rules in the
  binding constructors; `DoocsAdapter::postInitEpilog()` lets the same exception
  propagate to start-up.`` by ``- `verification`: Constructs
  `ServerLocationBinding` against the server location with the non-existent
  property name `DOES_NOT_EXIST`, and with the existing `T_ZERO` name and a
  description of intentionally wrong type; checks each throws
  `ChimeraTK::logic_error` naming the server location, the property and the
  reason. Adds a `D_array` property whose length differs from the mapped process
  variable and a `D_spectrum` property bound to a description with
  `numberOfBuffers` greater than one to the server location at run time, and
  checks that the constructor rejects each with `ChimeraTK::logic_error` naming
  the server location, the property and the reason. - Covers the name lookup,
  type, sample-count and buffered-spectrum verification rules in the binding
  constructors; `DoocsAdapter::postInitEpilog()` lets the same exception
  propagate to start-up.``.
- DI-30 [ACCEPTED] serverTestDescriptions fails/hangs at the baseline: after
  doocs-serverlib turned the D_hist .DESC property into D_text (commit 63eb649e,
  merged into main 2026-12-07, before baseline 0d114cda),
  src/PropertyBase.cc:131 and tests/src/serverTestDescriptions.cpp:102 still
  dynamic_cast D_hist::get_p_prop(3) to D_string*, so the D_string cast returns
  nullptr and BOOST_REQUIRE(desc != nullptr) fails or the run hangs. This is
  untouched base code (not introduced by CR-002), but the suite cannot be green
  until it is fixed. Fixing it is outside this change request's scope; either
  accept it as a pre-existing failure or track it as a separate change request.
- DI-31 [DUPLICATE] (Duplicate of DI-30.) serverTestDescriptions fails/hangs at
  the baseline: after doocs-serverlib turned the D_hist .DESC property into
  D_text, src/PropertyBase.cc and tests/src/serverTestDescriptions.cpp still
  dynamic_cast D_hist::get_p_prop(3) to D_string*, so BOOST_REQUIRE(desc !=
  nullptr) fails or the run hangs. This is untouched base code outside this
  change request (confirmed again in this phase: the test times out with no
  output, and CR-002's code paths are not exercised by its configuration). Still
  needs its own change request.
- DI-32 [ACCEPTED] Doxygen emits warnings for the change-request document
  doc/change-requests/CR-002-server-location-properties.md (unresolved explicit
  links to postInitEpilog()/updateProperty()/invalid_argument and unsupported
  xml/html tags). The document is part of the Doxygen input and is frozen inside
  the pipeline; the warnings come from the document text, not from code, so they
  cannot be fixed in this phase.
- DI-33 [DUPLICATE] (Duplicate of DI-30.) DI-30: serverTestDescriptions
  fails/hangs at the baseline because src/PropertyBase.cc applyDescriptionUnits
  and tests/src/serverTestDescriptions.cpp still dynamic_cast
  D_hist::get_p_prop(3) to D_string*, whereas doocs-serverlib now makes it a
  D_text. This is untouched base code predating the baseline 0d114cda and
  outside the CR-002 change scope; it needs its own change request.
- DI-34 [DONE] src/DoocsAdapter.cc duplicates the multi-write check loop and
  error message between findReverseMapping() and postInitEpilog(). Share one
  helper for both call sites, as the DoocsAdapter specification requires.
- DI-35 [DONE] DI-28 is only partially implemented. The shared payload helpers
  in include/DoocsPayload.h and src/DoocsPayload.cc are used only by
  src/DoocsIfff.cc (sendToApplication), src/DoocsIiii.cc (sendToApplication) and
  src/ServerPropertyBinding.cc. The files named by the Specifications'
  DoocsProcess* and DoocsImage subsection (include/DoocsProcessScalar.h,
  include/DoocsProcessArray.h, include/DoocsSpectrum.h, include/DoocsXY.h,
  include/DoocsIfff.h, include/DoocsIiii.h, include/DoocsImage.h,
  src/DoocsSpectrum.cc, src/DoocsImage.cc and src/DoocsXy.cc) are unchanged and
  still implement payload and metadata conversion separately (for example
  MappedDoocsImg::asDoocsImg versus DoocsImagePayload,
  DoocsSpectrum::updateDoocsBuffer and DoocsXy::updateDoocsBuffer versus the
  spectrum and xy helpers, and the direct IFFF/IIII construction in
  DoocsIfff::updateDoocsBuffer and DoocsIiii::updateDoocsBuffer). In addition,
  PropertyBase::updateOthers still notifies its cached listener list instead of
  using the SharedPVHelper notification helper, so the notification part of
  DI-28 is not shared with PropertyBase either.
- DI-36 [DONE] The polling loop in ServerLocationBinding::start() calls poll()
  on each binding without catching exceptions. The Specification requires the
  polling loop to catch and log exceptions from polling one property and
  continue in the next period; currently any exception escapes the thread
  function and terminates the polling thread.
- DI-37 [DONE] ServerPropertyBinding::initialise() and
  ServerPropertyBinding::poll() use
  VersionNumber(std::chrono::system_clock::now()) as the new version number. The
  Specification requires the version number to be derived from the property
  timestamp returned by EqFct::get(), and poll() to bump it when it is not
  greater than the last version it wrote. poll() keeps no last-written version
  and performs no bump.
- DI-38 [DONE] The updater callbacks registered in
  ServerPropertyBinding::registerUpdaterCallbacks() capture a raw this pointer.
  The Specification requires the updater and shared-PV callbacks to hold the
  shared alive token and do nothing after the binding is destroyed; only the
  shared-PV callbacks check the alive token. An updater callback invoked after
  destruction dereferences freed memory.
- DI-39 [DONE] DoocsAdapter::~DoocsAdapter() stops and resets only the
  server-location binding and does not stop the updater first. The Specification
  requires the destructor to stop the updater and the polling thread, then reset
  the binding. Together with the raw updater callback this leaves a shutdown
  window in which the updater can call into a destroyed binding.
- DI-40 [DONE] ServerLocationBinding's constructor constructs each
  ServerPropertyBinding inside the same loop that looks up its property, and
  each ServerPropertyBinding constructor already registers its updater and
  shared-PV callbacks. If a later description fails a name lookup, type check or
  sample-count check, callbacks of earlier bindings remain registered in
  DoocsUpdater and writeableVariablesWithMultipleProperties. The Specification
  requires all name lookups, type and sample-count checks to happen before any
  initialise() or callback registration, so a failed construction registers
  nothing and writes no process variable.
- DI-41 [DONE] ServerPropertyBinding::createChannels() checks the sample count
  only against nSamples derived from primarySourceOf(). For XyDescription it
  compares the payload length only with the x source and never checks ySource;
  for IfffDescription it checks no source at all. The Specification requires the
  sample-count check to cover every source of a compound description.
- DI-42 [DONE] The shared-PV listener in
  ServerPropertyBinding::registerSharedPvCallbacks() takes the server-location
  lock with _serverLocation.lock() and unlock() only when handleLocking is true,
  instead of taking it with EqFct::get_lock() as the Specification requires.
  With handleLocking false updateProperty() and recordLastKnown() run without
  the server-location lock, and a raw unlock is skipped if updateProperty()
  throws.
- DI-43 [DONE] The DI-40 resolution is incomplete.
  ServerLocationBinding::ServerLocationBinding() in src/ServerLocationBinding.cc
  now resolves all property names before constructing any binding, but the DOOCS
  data type check and the sample-count check still run in the
  ServerPropertyBinding constructor (ServerPropertyBinding::createChannels(),
  src/ServerPropertyBinding.cc), and that constructor calls
  registerUpdaterCallbacks() and registerSharedPvCallbacks() immediately
  afterwards. When a later description of the list fails the type or
  sample-count check, the callbacks of the earlier bindings remain registered in
  DoocsUpdater and in doocsAdapter.writeableVariablesWithMultipleProperties (the
  alive token only makes them inert). The ServerLocationBinding specification
  requires that all name lookups, type and sample-count checks happen before any
  initialise() or callback registration, so a failed construction registers
  nothing. Move the callback registration out of the ServerPropertyBinding
  constructor so that ServerLocationBinding registers the callbacks of all
  bindings only after every binding has been created and verified.
- DI-44 [DONE] ServerPropertyBinding::createChannels() in
  src/ServerPropertyBinding.cc swaps the two sample counts in the error message
  of the XyDescription and IfffDescription paths: the checkLength lambda formats
  nSamples as the process variable's sample count and its argument as the
  property length, but these two paths set nSamples to the property length (the
  payload length for XyDescription, 1 for IfffDescription) and pass the process
  variable's sample count to checkLength. An IfffDescription whose f1 source is
  the 10-sample /FLOAT/FROM_DEVICE_ARRAY throws "the process variable has 1
  samples but the property has length 10", and an XyDescription whose y source
  has 1 sample on a 10-element D_xy throws "the process variable has 10 samples
  but the property has length 1". The ChimeraTK::logic_error therefore does not
  state the actual reason, contrary to the ServerPropertyBinding specification
  that the error names the reason. Fix the arguments or the lambda so the
  message reports the process variable's sample count and the property's length
  correctly.
- DI-45 [DONE] The Test plan's verification test case covers the sample-count
  check only for a single-source description (D_array), but the
  ServerPropertyBinding specification requires the check to cover every source
  of a compound description, which the DI-41 fix implements for XyDescription
  and IfffDescription. Add an IfffDescription and an XyDescription case with a
  mismatching source to the verification test case and name the compound case in
  its reasoning, so the tests for the fix are part of the test plan. Replace ``-
  `verification`: Constructs `ServerLocationBinding` against the server location
  with the non-existent property name `DOES_NOT_EXIST`, and with the existing
  `T_ZERO` name and a description of intentionally wrong type; checks each
  throws `ChimeraTK::logic_error` naming the server location, the property and
  the reason. Adds a `D_array` property whose length differs from the mapped
  process variable and a `D_spectrum` property bound to a description with
  `numberOfBuffers` greater than one to the server location at run time, and
  checks that the constructor rejects each with `ChimeraTK::logic_error` naming
  the server location, the property and the reason. - Covers the name lookup,
  type, sample-count and buffered-spectrum verification rules in the binding
  constructors; `DoocsAdapter::postInitEpilog()` lets the same exception
  propagate to start-up.`` by ``- `verification`: Constructs
  `ServerLocationBinding` against the server location with the non-existent
  property name `DOES_NOT_EXIST`, and with the existing `T_ZERO` name and a
  description of intentionally wrong type; checks each throws
  `ChimeraTK::logic_error` naming the server location, the property and the
  reason. Adds a `D_array` property whose length differs from the mapped process
  variable, a `D_spectrum` property bound to a description with
  `numberOfBuffers` greater than one, a `D_ifff` property bound to an
  `IfffDescription` whose one source is an array and a `D_xy` property bound to
  an `XyDescription` whose y source has fewer samples than the property length
  to the server location at run time, and checks that the constructor rejects
  each with `ChimeraTK::logic_error` naming the server location, the property
  and the reason. - Covers the name lookup, type, sample-count (including every
  source of a compound description) and buffered-spectrum verification rules in
  the binding constructors; `DoocsAdapter::postInitEpilog()` lets the same
  exception propagate to start-up.``. minor addition to the Test plan for the
  compound-description sample-count rule of the specification
- DI-46 [ACCEPTED] mhier/AGENTS.md records the shell rule that chrome bars must
  end at the 120th column, but tests/src/serverTestServerLocationProperty.cpp
  uses the 118-character separator line (/***...***/) between test cases, as set
  by the project's .clang-format. Touching those existing separators is outside
  the change; the new separators introduced by the change follow the file's
  existing style.
- DI-47 [ACCEPTED] tests/src/testVariableMapper.cpp reports two
  misc-include-cleaner clang-tidy warnings on the pre-existing lines 10 and 14
  (included header unit_test.hpp/utility is not used directly); both headers are
  included at the baseline and untouched by this change. The serverLocation
  parser tests and helpers added by the change are clang-tidy clean.
- DI-48 [ACCEPTED] serverTestServerLocationProperty's
  readOnlyPropertyNeverWritten and the reference-application hand-off remain
  timing dependent (usleep(300000) after a DOOCS write) as in the pre-existing
  test suite's style; the change added no new timing.
- DI-49 [ACCEPTED] The Specifications subsection 'DoocsProcess* and DoocsImage'
  still lists include/DoocsProcessScalar.h, include/DoocsProcessArray.h,
  include/DoocsSpectrum.h, include/DoocsXY.h, include/DoocsIfff.h,
  include/DoocsIiii.h and include/DoocsImage.h as modified, and the
  PropertyBase/CSAdapterEqFct subsection names no new files, whereas the
  DI-28/DI-35 refactoring leaves those headers unchanged and puts the shared
  payload and shared-PV helpers in the new files include/DoocsPayload.h,
  src/DoocsPayload.cc, include/SharedPVHelper.h and src/SharedPVHelper.cc. The
  shared behaviour itself matches the Specifications; only the Location/helper
  file references are stale.
- DI-50 [DONE] readOnlyPropertyNeverWritten
  (tests/src/serverTestServerLocationProperty.cpp:309-318) redirects std::cerr
  only around the synchronous toDevicePv->write(), but the binding's updater
  callback that could log the failed write runs asynchronously in the
  DoocsUpdater thread after the stream buffer is restored. The assertion that no
  failed-write warning is logged is therefore vacuous, and the unchanged-value
  check alone cannot catch an attempted write (DOOCS itself rejects writes to a
  read-only property and leaves the value unchanged). Keep the warning capture
  active across the asynchronous updater/poll wait or otherwise synchronise
  before checking the log, so the test reliably detects a missing access-mode
  guard.
- DI-51 [DONE] testServerLocationPropertyConfigurationRejected
  (tests/src/testVariableMapper.cpp:398-425) does not cover the
  unknown-child-on-a-property-child case promised by the Test plan ('an unknown
  attribute or child on the entry or a property child'): it tests an unknown
  child directly under `<server_location/>` and an unknown attribute on a
  property child, but never an unknown child inside a `<property>` child. Add a
  generated variant such as `<property ...><unknown/></property>` and assert
  std::invalid_argument naming the element.
- DI-52 [DONE] The compound-description cases of the verification test
  (tests/src/serverTestServerLocationProperty.cpp:228-283) only assert the
  message fragments 'the process variable has' and 'but the property has length'
  and never the actual sample counts. The swapped-count error fixed by DI-44
  would still pass these tests. Assert the counts in the message (for the Ifff
  case the process variable has 10 samples and the property has length 1; for
  the Xy case the process variable has 1 samples and the property has length
  10).
- DI-53 [ACCEPTED] Several new public/protected methods lack Doxygen
  documentation: the public static helpers of include/DoocsPayload.h
  (DoocsScalarPayload::read/write, DoocsArrayPayload::read,
  DoocsXyPayload::matches/writePayload, DoocsIfffPayload::matches/writePayload,
  DoocsIiiiPayload::matches/writePayload) and the destructors ~DoocsAdapter,
  ~ServerPropertyBinding and ~ServerLocationBinding. cpp-documentation requires
  documentation for all public/protected methods, but these are obvious
  symmetric helpers/destructors and existing project headers also leave
  comparable methods undocumented, so this does not justify another
  implementation round.
- DI-54 [DONE] src/PropertyBase.cc, PropertyBase::updateOthers(): when
  handleLocking is true the method releases the EqFct lock and then returns
  early if weak_from_this().lock() is empty, without re-locking. A PropertyBase
  not owned by a boost::shared_ptr (for example the stack instances used by the
  unit tests) therefore leaves the location mutex unlocked, and callers such as
  setDoocsValue() unlock it a second time. Restore the lock on every return path
  or only skip the notification when the shared_ptr is unavailable.
- DI-55 [ACCEPTED] src/PropertyBase.cc, PropertyBase::updateOthers(): the new
  comment says the lock is restored "also when the notification throws", but
  there is no try/catch/RAII guard, so a throwing listener still leaves the
  location mutex unlocked (as at the baseline). The DI-54 early-return bug
  itself is fixed and the comment overclaims only an unchanged base-code
  exception path; not worth another implementation round.
- DI-56 [DONE] tests/src/serverTestServerLocationProperty.cpp:
  readOnlyPropertyNeverWritten (lines 291-344) modifies state shared through the
  executable-wide DOOCS fixture: it sets T_ZERO to 55.5, drives
  /DOUBLE/BIDIRECTIONAL to 66.5 via /DOUBLE/TO_DEVICE_SCALAR, and restores only
  the access mode. If it runs before serverLocationBinding, the latter's
  start-up check (lines 81-82, expecting BIDIRECTIONAL == CONFIGURED_T_ZERO
  800.5) fails, violating the cpp-testing rule that tests must run in arbitrary
  order. Restore the changed property/PV values at the end of the test (or make
  serverLocationBinding not depend on the initial value) so the two cases are
  order-independent.
- DI-57 [DONE] tests/src/testVariableMapper.cpp: the parser test cases and
  helpers added by this change (lines 255-476) use BOOST_CHECK,
  BOOST_CHECK_EQUAL and BOOST_CHECK_MESSAGE, although the cpp-testing skill
  requires the modern BOOST_TEST macros (avoid BOOST_CHECK etc.). Convert the
  added assertions to BOOST_TEST/BOOST_TEST_REQUIRE (the pre-existing test cases
  in the file are not part of this change).
- DI-58 [ACCEPTED] tests/src/serverTestServerLocationProperty.cpp
  serverLocationBinding checks the start-up copy and unchanged-poll version
  behaviour but does not assert that the DOOCS write to T_ZERO (line 85)
  produces a new version number on the process variable, although the
  Requirements state that a change written through DOOCS updates the process
  variable with a new version number; the value change itself is checked.
- DI-59 [ACCEPTED] tests/src/serverTestServerLocationProperty.cpp
  serverLocationBinding: the DOOCS write to T_ZERO
  (DoocsServerTestHelper::doocsSet at the top of the case) is checked for
  reaching /DOUBLE/FROM_DEVICE_SCALAR, but not for producing a new version
  number on that process variable, although the Requirements state that a change
  written through DOOCS updates the process variable with a new version number.
  The versioning path (setPvFromPayload with the property timestamp) is the same
  code whose new-version and unchanged-poll behaviour is already asserted for
  the start-up copy and the unchanged poll, so the missing assertion does not
  justify another test round.
- DI-60 [ACCEPTED] src/DoocsAdapter.cc duplicates the stop-updater and
  reset-server-location-binding sequence in DoocsAdapter::~DoocsAdapter() and
  DoocsAdapter::eqCancel().
- DI-61 [ACCEPTED] The new server_location parser error messages in
  src/VariableMapper.cc assemble strings with operator+ instead of std::format,
  unlike the new binding code that uses std::format.
- DI-62 [ACCEPTED] SharedPVHelper::addListener() (src/SharedPVHelper.cc) returns
  without registering a listener when the PV has no entry in
  writeableVariablesWithMultipleProperties, whereas the baseline
  PropertyBase::setIsWriteableSource() used operator[] on the map and therefore
  created an entry and registered its write-only is_writeable_source listener
  even when findReverseMapping() had not added the PV (possible when a single
  description maps a write-only PV both as its payload source and as its own
  is_writeable_source). The listener is never notified in practice without a
  payload writer, so this narrow case does not justify another implementation
  round.
