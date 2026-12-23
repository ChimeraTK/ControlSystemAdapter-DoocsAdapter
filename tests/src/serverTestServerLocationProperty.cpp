// SPDX-FileCopyrightText: Deutsches Elektronen-Synchrotron DESY, MSK, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later

#define BOOST_TEST_MODULE serverTestServerLocationProperty

#include <boost/test/included/unit_test.hpp> // NOLINT(misc-include-cleaner) Boost.Test macros are not traced
// boost unit_test needs to be included before serverBasedTestTools.h
#include "DoocsAdapter.h"
#include "serverBasedTestTools.h"

#include <doocs-server-test-helper/doocsServerTestHelper.h>

extern const char* object_name;
#include "DoocsUpdater.h"
#include "PropertyDescription.h"
#include "ServerLocationBinding.h"

#include <ChimeraTK/ControlSystemAdapter/ControlSystemPVManager.h>

// the fixture macro of serverBasedTestTools.h uses ThreadedDoocsServer
#include <doocs-server-test-helper/ThreadedDoocsServer.h> // NOLINT(misc-include-cleaner)
#include <doocs/D_array.h>
#include <doocs/EqFctSvr.h>

#include <iostream>
#include <sstream>
#include <string>

using namespace boost::unit_test_framework;
using namespace boost::unit_test;
using namespace ChimeraTK;

DOOCS_ADAPTER_DEFAULT_FIXTURE

constexpr const char* SERVER_LOCATION_NAME = "serverTestServerLocationProperty._SVR";
constexpr const char* T_ZERO_ADDRESS = "//serverTestServerLocationProperty._SVR/T_ZERO";
constexpr const char* BIDIRECTIONAL_PV = "DOUBLE/BIDIRECTIONAL";
constexpr const char* TO_DEVICE_PV = "DOUBLE/TO_DEVICE_SCALAR";
constexpr const char* FROM_DEVICE_PV = "DOUBLE/FROM_DEVICE_SCALAR";

/// The T_ZERO value configured in the .conf file
constexpr double CONFIGURED_T_ZERO = 800.5;

/**********************************************************************************************************************/

/// Read the current process variable value on the control-system side, ignoring the version number.
template<typename T>
static T readPv(std::string const& pvName) {
  auto pv = doocsAdapter.getControlSystemPVManager()->getProcessArray<T>(pvName);
  pv->readLatest();
  return pv->accessData(0);
}

/// Get the control-system side process variable for direct version number access.
template<typename T>
static ProcessArray<T>::SharedPtr pv(std::string const& pvName) {
  return doocsAdapter.getControlSystemPVManager()->getProcessArray<T>(pvName);
}

/**********************************************************************************************************************/

/// Count the locations the DOOCS server currently has.
static size_t numberOfLocations() {
  size_t count = 0;
  doocs::for_each_location([&count](EqFct&) { ++count; });
  return count;
}

/**********************************************************************************************************************/

/// The binding of a server-location property to a process variable works end to end: start-up copy, polling in
/// both directions, version numbers, echo suppression and no creation or modification of DOOCS properties or
/// locations.
BOOST_AUTO_TEST_CASE(serverLocationBinding) {
  // start-up copies T_ZERO into the writable process variable /DOUBLE/BIDIRECTIONAL, with a new version number.
  // The process variable is read by the updater of the server-location binding, so it is part of a ReadAnyGroup
  // and must not be read directly. Its buffer and version number carry the value written at start-up. The .conf
  // sets the DOOCS property DOUBLE/TO_DEVICE_SCALAR to the same value, because the reference application copies
  // TO_DEVICE_SCALAR into DOUBLE/BIDIRECTIONAL.
  auto bidirectionalPv = pv<double>(BIDIRECTIONAL_PV);
  BOOST_TEST(bidirectionalPv->getVersionNumber() != VersionNumber(nullptr));
  BOOST_TEST(bidirectionalPv->accessData(0) == CONFIGURED_T_ZERO);

  // a DOOCS write reaches /DOUBLE/FROM_DEVICE_SCALAR through the polling thread
  DoocsServerTestHelper::doocsSet<double>(T_ZERO_ADDRESS, 123.25);
  CHECK_WITH_TIMEOUT(readPv<double>(FROM_DEVICE_PV) == 123.25);
  BOOST_TEST(DoocsServerTestHelper::doocsGet<double>(T_ZERO_ADDRESS) == 123.25);

  // a write of /DOUBLE/TO_DEVICE_SCALAR by the application reaches the existing property through its normal set()
  auto toDevicePv = pv<double>(TO_DEVICE_PV);
  toDevicePv->accessData(0) = 42.5;
  toDevicePv->write();
  CHECK_WITH_TIMEOUT(DoocsServerTestHelper::doocsGet<double>(T_ZERO_ADDRESS) == 42.5);

  // an unchanged poll adds no version
  auto fromDevicePv = pv<double>(FROM_DEVICE_PV);
  fromDevicePv->readLatest();
  auto versionBefore = fromDevicePv->getVersionNumber();
  usleep(300000); // several poll periods (poll_period is 50 ms)
  fromDevicePv->readLatest();
  BOOST_TEST(fromDevicePv->getVersionNumber() == versionBefore);

  // no extra location is created: besides the server location only the mapped DOUBLE location exists
  BOOST_TEST(numberOfLocations() == 2);
  BOOST_TEST(find_device(SERVER_LOCATION_NAME) == get_syslocation());

  // the server location's property list is unchanged by the binding and stays so while polling
  auto* serverLocation = get_syslocation();
  BOOST_REQUIRE(serverLocation != nullptr);
  auto const propertiesBefore = serverLocation->list_properties();
  usleep(300000); // several poll periods (poll_period is 50 ms)
  auto const propertiesAfter = serverLocation->list_properties();
  BOOST_TEST(propertiesAfter.size() == propertiesBefore.size());
  BOOST_TEST(serverLocation->find_property("T_ZERO") != nullptr);

  // property-configuring attributes in the mapping leave the existing property's access mode, description and
  // persistence unchanged
  auto* property = serverLocation->find_property("T_ZERO");
  BOOST_REQUIRE(property != nullptr);
  BOOST_TEST(property->get_access() == ACCESS_RW);
  BOOST_TEST(property->comment() == "no bunches before this value");
  BOOST_TEST(property->d_store());
}

/**********************************************************************************************************************/

/// The binding constructors verify the existing property: a missing property, a data type mismatch, a sample-count
/// mismatch (including every source of a compound description) and a buffered spectrum property are rejected with a
/// ChimeraTK::logic_error naming the server location, the property and the reason.
BOOST_AUTO_TEST_CASE(verification) {
  auto* serverLocation = get_syslocation();
  BOOST_REQUIRE(serverLocation != nullptr);

  // non-existent property name
  {
    auto description = std::make_shared<AutoPropertyDescription>();
    description->name = "DOES_NOT_EXIST";
    description->source = "/" + std::string(BIDIRECTIONAL_PV);
    std::list<std::shared_ptr<PropertyDescription>> descriptions{description};

    bool thrown = false;
    try {
      ServerLocationBinding binding(*serverLocation, descriptions, *doocsAdapter.updater);
    }
    catch(ChimeraTK::logic_error& e) {
      thrown = true;
      std::string const what = e.what();
      BOOST_TEST(what.find(SERVER_LOCATION_NAME) != std::string::npos);
      BOOST_TEST(what.find("DOES_NOT_EXIST") != std::string::npos);
      BOOST_TEST(what.find("does not exist") != std::string::npos);
    }
    BOOST_TEST(thrown);
  }

  // existing T_ZERO property, but a description with an intentionally wrong type: the mapping describes an int
  // scalar, whereas the property holds a double
  {
    auto description = std::make_shared<AutoPropertyDescription>();
    description->name = "T_ZERO";
    description->source = "/" + std::string(BIDIRECTIONAL_PV);
    description->dataType = AutoPropertyDescription::DataType::Int;
    std::list<std::shared_ptr<PropertyDescription>> descriptions{description};

    bool thrown = false;
    try {
      ServerLocationBinding binding(*serverLocation, descriptions, *doocsAdapter.updater);
    }
    catch(ChimeraTK::logic_error& e) {
      thrown = true;
      std::string const what = e.what();
      BOOST_TEST(what.find(SERVER_LOCATION_NAME) != std::string::npos);
      BOOST_TEST(what.find("T_ZERO") != std::string::npos);
      BOOST_TEST(what.find("data type") != std::string::npos);
    }
    BOOST_TEST(thrown);
  }

  // existing D_array property whose length differs from the sample count of the mapped process variable: the
  // process variable /DOUBLE/FROM_DEVICE_ARRAY has 10 samples, the property is created with 20 elements
  {
    auto* arrayProperty = new doocs::D_array<double>("SAMPLE_COUNT_MISMATCH", 20, serverLocation);
    serverLocation->add_property(arrayProperty);

    auto description = std::make_shared<AutoPropertyDescription>();
    description->name = "SAMPLE_COUNT_MISMATCH";
    description->source = "/DOUBLE/FROM_DEVICE_ARRAY";
    std::list<std::shared_ptr<PropertyDescription>> descriptions{description};

    bool thrown = false;
    try {
      ServerLocationBinding binding(*serverLocation, descriptions, *doocsAdapter.updater);
    }
    catch(ChimeraTK::logic_error& e) {
      thrown = true;
      std::string const what = e.what();
      BOOST_TEST(what.find(SERVER_LOCATION_NAME) != std::string::npos);
      BOOST_TEST(what.find("SAMPLE_COUNT_MISMATCH") != std::string::npos);
      BOOST_TEST(what.find("samples") != std::string::npos);
    }
    BOOST_TEST(thrown);
  }

  // existing D_spectrum property with more than one buffer, bound to a description whose numberOfBuffers is greater
  // than one: a buffered spectrum property is rejected
  {
    auto* spectrumProperty = new D_spectrum("BUFFERED_SPECTRUM", 10, serverLocation, 2, DATA_A_FLOAT);
    serverLocation->add_property(spectrumProperty);

    auto description = std::make_shared<SpectrumDescription>();
    description->name = "BUFFERED_SPECTRUM";
    description->source = "/FLOAT/FROM_DEVICE_ARRAY";
    description->numberOfBuffers = 2;
    std::list<std::shared_ptr<PropertyDescription>> descriptions{description};

    bool thrown = false;
    try {
      ServerLocationBinding binding(*serverLocation, descriptions, *doocsAdapter.updater);
    }
    catch(ChimeraTK::logic_error& e) {
      thrown = true;
      std::string const what = e.what();
      BOOST_TEST(what.find(SERVER_LOCATION_NAME) != std::string::npos);
      BOOST_TEST(what.find("BUFFERED_SPECTRUM") != std::string::npos);
      BOOST_TEST(what.find("buffered") != std::string::npos);
    }
    BOOST_TEST(thrown);
  }

  // existing D_ifff property bound to an IfffDescription whose f1 source is an array: every source of a compound
  // description is checked, and the error names the process variable's sample count and the property's length
  {
    auto* ifffProperty = new D_ifff(serverLocation, "IFFF_ARRAY_SOURCE");
    serverLocation->add_property(ifffProperty);

    auto description = std::make_shared<IfffDescription>();
    description->name = "IFFF_ARRAY_SOURCE";
    description->i1Source = "/INT/FROM_DEVICE_SCALAR";
    description->f1Source = "/FLOAT/FROM_DEVICE_ARRAY";
    description->f2Source = "/DOUBLE/FROM_DEVICE_SCALAR";
    description->f3Source = "/SHORT/FROM_DEVICE_SCALAR";
    std::list<std::shared_ptr<PropertyDescription>> descriptions{description};

    bool thrown = false;
    try {
      ServerLocationBinding binding(*serverLocation, descriptions, *doocsAdapter.updater);
    }
    catch(ChimeraTK::logic_error& e) {
      thrown = true;
      std::string const what = e.what();
      BOOST_TEST(what.find(SERVER_LOCATION_NAME) != std::string::npos);
      BOOST_TEST(what.find("IFFF_ARRAY_SOURCE") != std::string::npos);
      BOOST_TEST(what.find("the process variable has 10 samples but the property has length 1") != std::string::npos);
    }
    BOOST_TEST(thrown);
  }

  // existing D_xy property bound to an XyDescription whose y source has fewer samples than the property length:
  // both sources of the compound description are checked, and the error names the process variable's sample count
  // and the property's length
  {
    auto* xyProperty = new D_xy("XY_SHORT_Y", 10, serverLocation);
    serverLocation->add_property(xyProperty);

    auto description = std::make_shared<XyDescription>();
    description->name = "XY_SHORT_Y";
    description->xSource = "/FLOAT/FROM_DEVICE_ARRAY";
    description->ySource = "/DOUBLE/FROM_DEVICE_SCALAR";
    std::list<std::shared_ptr<PropertyDescription>> descriptions{description};

    bool thrown = false;
    try {
      ServerLocationBinding binding(*serverLocation, descriptions, *doocsAdapter.updater);
    }
    catch(ChimeraTK::logic_error& e) {
      thrown = true;
      std::string const what = e.what();
      BOOST_TEST(what.find(SERVER_LOCATION_NAME) != std::string::npos);
      BOOST_TEST(what.find("XY_SHORT_Y") != std::string::npos);
      BOOST_TEST(what.find("the process variable has 1 samples but the property has length 10") != std::string::npos);
    }
    BOOST_TEST(thrown);
  }
}

/**********************************************************************************************************************/

/// A read-only existing property is never written from a process variable. The mapping only binds T_ZERO to
/// /DOUBLE/BIDIRECTIONAL, so the shared process variable is written by the application: the reference application
/// copies /DOUBLE/TO_DEVICE_SCALAR into BIDIRECTIONAL. The binding's updater callback must not write the read-only
/// property.
BOOST_AUTO_TEST_CASE(readOnlyPropertyNeverWritten) {
  auto* serverLocation = get_syslocation();
  BOOST_REQUIRE(serverLocation != nullptr);
  auto* property = serverLocation->find_property("T_ZERO");
  BOOST_REQUIRE(property != nullptr);

  // bring the property to a known value, then make it read-only at run time
  DoocsServerTestHelper::doocsSet<double>(T_ZERO_ADDRESS, 55.5);
  CHECK_WITH_TIMEOUT(DoocsServerTestHelper::doocsGet<double>(T_ZERO_ADDRESS) == 55.5);
  {
    auto lock = serverLocation->get_lock();
    property->set_ro_access();
  }

  // write /DOUBLE/TO_DEVICE_SCALAR from the application: the reference application copies it into BIDIRECTIONAL, so
  // the binding's updater callback runs. It must not attempt to write the read-only property: the DOOCS layer would
  // reject such a write and the binding would log it, so no warning is emitted.
  //
  // The binding's updater callback runs asynchronously in the DoocsUpdater thread, after the write() returns, so
  // the std::cerr redirection must stay active across the whole wait. The wait ends once the updater has consumed the
  // new BIDIRECTIONAL value (the version number of the element in the updater's ReadAnyGroup advances) and one poll
  // period has passed, so the callback has run before the captured output is checked.
  auto const* const bidirectionalElement = [&]() -> ChimeraTK::TransferElementAbstractor const* {
    for(const auto& element : doocsAdapter.updater->getElementsToRead()) {
      if(element.getName() == "/" + std::string(BIDIRECTIONAL_PV)) {
        return &element;
      }
    }
    return nullptr;
  }();
  BOOST_REQUIRE(bidirectionalElement != nullptr);
  auto const versionBefore = bidirectionalElement->getVersionNumber();

  std::ostringstream errorOutput;
  auto* oldErrorBuffer = std::cerr.rdbuf(errorOutput.rdbuf());
  auto toDevicePv = pv<double>(TO_DEVICE_PV);
  toDevicePv->accessData(0) = 66.5;
  toDevicePv->write();

  // the updater callback may not log anything, so wait for the version number to advance instead of for a log line
  TEST_WITH_TIMEOUT(bidirectionalElement->getVersionNumber() > versionBefore);
  usleep(300000); // several poll periods (poll_period is 50 ms) with the capture still active
  std::cerr.rdbuf(oldErrorBuffer);

  BOOST_TEST(bidirectionalElement->getVersionNumber() > versionBefore);
  BOOST_TEST(errorOutput.str().find("writing property 'T_ZERO' failed") == std::string::npos);
  BOOST_TEST(DoocsServerTestHelper::doocsGet<double>(T_ZERO_ADDRESS) == 55.5);

  // restore the access mode and the value of the property, both shared with the other test case: the server
  // location, its properties and the process variables are created once for the whole test executable. The DOOCS
  // write to T_ZERO is polled into BIDIRECTIONAL, and TO_DEVICE_SCALAR (copied into BIDIRECTIONAL by the reference
  // application) goes back to the configured value handed over at start-up.
  {
    auto lock = serverLocation->get_lock();
    property->set_rw_access();
  }
  DoocsServerTestHelper::doocsSet<double>(T_ZERO_ADDRESS, CONFIGURED_T_ZERO);
  CHECK_WITH_TIMEOUT(DoocsServerTestHelper::doocsGet<double>(T_ZERO_ADDRESS) == CONFIGURED_T_ZERO);
  CHECK_WITH_TIMEOUT(readPv<double>(FROM_DEVICE_PV) == CONFIGURED_T_ZERO);
  auto const restoreVersionBefore = bidirectionalElement->getVersionNumber();
  toDevicePv->accessData(0) = CONFIGURED_T_ZERO;
  toDevicePv->write();

  // wait until the reference application has copied the restored value into BIDIRECTIONAL and the binding has
  // written the restored property value into it, so the next test case finds the start-up state, and check that
  // the binding emitted no failed-write warning for the restored property
  std::ostringstream restoreErrorOutput;
  auto* oldRestoreErrorBuffer = std::cerr.rdbuf(restoreErrorOutput.rdbuf());
  TEST_WITH_TIMEOUT(bidirectionalElement->getVersionNumber() > restoreVersionBefore);
  usleep(300000); // several poll periods (poll_period is 50 ms) with the capture still active
  std::cerr.rdbuf(oldRestoreErrorBuffer);
  BOOST_TEST(restoreErrorOutput.str().find("writing property 'T_ZERO' failed") == std::string::npos);
  BOOST_TEST(DoocsServerTestHelper::doocsGet<double>(T_ZERO_ADDRESS) == CONFIGURED_T_ZERO);
}

/**********************************************************************************************************************/
