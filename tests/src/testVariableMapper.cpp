// SPDX-FileCopyrightText: Deutsches Elektronen-Synchrotron DESY, MSK, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later

#define BOOST_TEST_MODULE DoocsProcessArrayTest
#include "VariableMapper.h"

#include <ChimeraTK/Exception.h>

// Only after defining the name include the unit test header.
#include <boost/test/included/unit_test.hpp>

#include <cstdio>
#include <fstream>
#include <utility>
#include <vector>
using namespace ChimeraTK;

BOOST_AUTO_TEST_CASE(testCreation) {
  VariableMapper& vm = VariableMapper::getInstance();
  VariableMapper& vm2 = VariableMapper::getInstance();
  BOOST_CHECK(&vm == &vm2);
}

/** Here is the example tree on which the examples and tests are based:
 *\verbatim
/
├── A
│   ├── a
│   │   ├── di
│   │   └── do
│   └── b
├── B
│   ├── a
│   │   └── dr
│   └── c
│       ├── de
│       └── gne
├── C
│   ├── a
│   │   └── da
│   ├── b
│   │   └── ge
│   └── c
│       ├── be
│       └── de
└── DIRECT
    ├── DOUBLE
    ├── DOUBLE_ARRAY
    ├── INT
    └── INT_ARRAY
 *\endverbatim
 */
std::set<std::string> generateInputVariables() {
  std::set<std::string> inputVariables;
  inputVariables.insert("/A/a/di");
  inputVariables.insert("/A/a/do");
  inputVariables.insert("/A/b");
  inputVariables.insert("/B/a/dr");
  inputVariables.insert("/B/c/de");
  inputVariables.insert("/B/c/gne");
  inputVariables.insert("/C/a/da");
  inputVariables.insert("/C/b/ge");
  inputVariables.insert("/C/c/be");
  inputVariables.insert("/C/c/de"); // there also is a c/de in B
  inputVariables.insert("/DIRECT/DOUBLE");
  inputVariables.insert("/DIRECT/DOUBLE_ARRAY");
  inputVariables.insert("/DIRECT/INT");
  inputVariables.insert("/DIRECT/INT_ARRAY");

  return inputVariables;
}

void testXmlParsing(const std::string& xmlFile) {
  VariableMapper& vm = VariableMapper::getInstance();
  vm.prepareOutput(xmlFile, generateInputVariables());
  // vm.print();
  // only used for error handling. nothing tested here
}

BOOST_AUTO_TEST_CASE(testEvaluateBool) {
  // typo/ invalid syntax
  try {
    VariableMapper::evaluateBool("fale");
    BOOST_ERROR("testEvaluateBool did not throw as expected"); // LCOV_EXCL_LINE
  }
  catch(std::exception& e) {
    std::cout << " -- For manually checking the exception message for invalid "
                 "bool syntax:\n      "
              << e.what() << std::endl;
  }
  BOOST_CHECK(VariableMapper::evaluateBool("false") == false);
  BOOST_CHECK(VariableMapper::evaluateBool("False") == false);
  BOOST_CHECK(VariableMapper::evaluateBool("FALSE") == false);
  BOOST_CHECK(VariableMapper::evaluateBool("true"));
  BOOST_CHECK(VariableMapper::evaluateBool("True"));
  BOOST_CHECK(VariableMapper::evaluateBool("TRUE"));
  BOOST_CHECK(VariableMapper::evaluateBool("0") == false);
  BOOST_CHECK(VariableMapper::evaluateBool("1"));
}

BOOST_AUTO_TEST_CASE(testWrongGlobalDirectory) {
  // directory is not allowed in global imports, only when importing inside a
  // location
  try {
    testXmlParsing("variableTreeXml/wrongGlobalDirectory.xml");
    BOOST_ERROR("testWrongGlobalDirectory did not throw as expected."); // LCOV_EXCL_LINE
  }
  catch(std::exception& e) {
    std::cout << " -- For manually checking the exception message for "
                 "directory in global import:\n      "
              << e.what() << std::endl;
  }
}

BOOST_AUTO_TEST_CASE(testImportTooShort) {
  try {
    testXmlParsing("variableTreeXml/globalImportPartTooShort.xml");
    BOOST_ERROR("testImportTooShort did not throw as expected."); // LCOV_EXCL_LINE
  }
  catch(std::exception& e) {
    std::cout << " -- For manually checking the exception message for too "
                 "short tree depth:\n      "
              << e.what() << std::endl;
  }
}

BOOST_AUTO_TEST_CASE(testUnknownMainNode) {
  try {
    testXmlParsing("variableTreeXml/unknownMainNode.xml");
    BOOST_ERROR("testUnknownMainNode did not throw as expected"); // LCOV_EXCL_LINE
  }
  catch(std::exception& e) {
    std::cout << " -- For manually checking the exception message for unknown "
                 "main node:\n      "
              << e.what() << std::endl;
  }
}

BOOST_AUTO_TEST_CASE(testUnkownLocationNode) {
  try {
    testXmlParsing("variableTreeXml/unknownLocationNode.xml");
    BOOST_ERROR("testUnknownLocationNode did not throw as expected"); // LCOV_EXCL_LINE
  }
  catch(std::exception& e) {
    std::cout << " -- For manually checking the exception message for unknown "
                 "location node:\n      "
              << e.what() << std::endl;
  }
}

BOOST_AUTO_TEST_CASE(testCodeIsNotInt) {
  try {
    testXmlParsing("variableTreeXml/intentionallyBroken/codeIsNotInt.xml");
    BOOST_ERROR("testCodeIsNotInt did not throw as expected.");
  }
  catch(std::exception& e) {
    std::cout << " -- For manually checking the exception message for "
                 "code is not an integer:\n      "
              << e.what() << std::endl;
  }
}

BOOST_AUTO_TEST_CASE(testCodeIsTooSmall) {
  // code can also be empty code="" for an exception
  try {
    testXmlParsing("variableTreeXml/codeIsTooSmall.xml");
    BOOST_ERROR("testCodeIsTooSmall did not throw as expected.");
  }
  catch(std::exception& e) {
    std::cout << " -- For manually checking the exception message for "
                 "code must be > 1:\n      "
              << e.what() << std::endl;
  }
}

BOOST_AUTO_TEST_CASE(testCodeIsInconsisten) {
  // code can also be empty code="" for an exception
  try {
    testXmlParsing("variableTreeXml/codeIsInconsistent.xml");
    BOOST_ERROR("testCodeIsInconsisten did not throw as expected.");
  }
  catch(std::exception& e) {
    std::cout << " -- For manually checking the exception message for "
                 "code can not be different:\n      "
              << e.what() << std::endl;
  }
}

/**********************************************************************************************************************/

/// Write a mapping XML text to a temporary file in the build directory and return its name. The file is removed
/// when the helper object is destroyed, so the generated variants leave no fixtures in the source tree.
class GeneratedXml {
 public:
  explicit GeneratedXml(const std::string& xml);
  GeneratedXml(GeneratedXml const&) = delete;
  GeneratedXml& operator=(GeneratedXml const&) = delete;
  ~GeneratedXml();

  void parse() const;

 private:
  std::string _fileName;
};

/**********************************************************************************************************************/

GeneratedXml::GeneratedXml(const std::string& xml) : _fileName("generatedServerLocationTest.xml") {
  std::ofstream out(_fileName);
  out << xml;
}

GeneratedXml::~GeneratedXml() {
  std::remove(_fileName.c_str());
}

void GeneratedXml::parse() const {
  testXmlParsing(_fileName);
}

/**********************************************************************************************************************/

/// Base mapping with the root-level is_writeable=false (the unit test holds no process variables) and an empty
/// server_location entry; the variants insert their entry or property content before the closing tag.
static std::string serverLocationXml(const std::string& serverLocationContent) {
  return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
         "<device_server xmlns=\"https://github.com/ChimeraTK/ControlSystemAdapter-DoocsAdapter\">\n"
         "  <is_writeable>false</is_writeable>\n"
         "  <server_location>\n" +
      serverLocationContent +
      "  </server_location>\n"
      "</device_server>\n";
}

/**********************************************************************************************************************/

static std::string serverLocationXmlWithAttributes(const std::string& attributes, const std::string& content = "") {
  return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
         "<device_server xmlns=\"https://github.com/ChimeraTK/ControlSystemAdapter-DoocsAdapter\">\n"
         "  <is_writeable>false</is_writeable>\n"
         "  <server_location " +
      attributes + ">\n" + content +
      "  </server_location>\n"
      "</device_server>\n";
}

/**********************************************************************************************************************/

/// Run a generated XML variant which must be rejected with std::invalid_argument; the message must name the
/// offending element or attribute.
static void checkRejected(const std::string& xml, const std::string& offendingName) {
  GeneratedXml generated(xml);
  try {
    generated.parse();
    BOOST_ERROR("The generated server_location XML was not rejected: " + xml);
  }
  catch(std::invalid_argument& e) {
    std::string const what = e.what();
    BOOST_CHECK_MESSAGE(what.find(offendingName) != std::string::npos,
        "The exception message does not name '" + offendingName + "': " + what);
  }
}

/**********************************************************************************************************************/

BOOST_AUTO_TEST_CASE(testServerLocationPropertyConfig) {
  VariableMapper& vm = VariableMapper::getInstance();

  vm.prepareOutput("variableTreeXml/serverLocationProperty.xml", generateInputVariables());
  BOOST_CHECK(vm.hasServerLocation());
  BOOST_CHECK(vm.getServerLocationPollPeriod() == std::chrono::milliseconds(250));

  // one property child of each mapping element kind
  auto const& properties = vm.getServerLocationProperties();
  BOOST_CHECK_EQUAL(properties.size(), 7);
  auto descriptionFor = [&properties](const std::string& name) -> std::shared_ptr<PropertyDescription> {
    for(auto const& description : properties) {
      if(description->name == name) {
        return description;
      }
    }
    return nullptr;
  };
  BOOST_CHECK(dynamic_cast<AutoPropertyDescription*>(descriptionFor("PROPERTY").get()) != nullptr);
  BOOST_CHECK(dynamic_cast<SpectrumDescription*>(descriptionFor("SPECTRUM").get()) != nullptr);
  BOOST_CHECK(dynamic_cast<AutoPropertyDescription*>(descriptionFor("ARRAY").get()) != nullptr);
  BOOST_CHECK(dynamic_cast<XyDescription*>(descriptionFor("XY").get()) != nullptr);
  BOOST_CHECK(dynamic_cast<IfffDescription*>(descriptionFor("IFFF").get()) != nullptr);
  BOOST_CHECK(dynamic_cast<IiiiDescription*>(descriptionFor("IIII").get()) != nullptr);
  BOOST_CHECK(dynamic_cast<ImageDescription*>(descriptionFor("IMAGEC").get()) != nullptr);

  // the server location is kept apart from getAllLocations(): the fixture has no location entry, and the server
  // location descriptions carry an empty location name, so any of them in _descriptions would show up here
  BOOST_CHECK(vm.getAllLocations().empty());
  size_t numberOfServerLocationProperties = 0;
  for(auto const& description : vm.getAllProperties()) {
    for(auto const& serverLocationDescription : properties) {
      if(description == serverLocationDescription) {
        ++numberOfServerLocationProperties;
      }
    }
  }
  BOOST_CHECK_EQUAL(numberOfServerLocationProperties, 7);

  // a generated variant without poll_period uses the default; a second parse calls clear(), which also resets the
  // poll period to its default
  GeneratedXml defaultPollPeriod(
      serverLocationXml("    <property source=\"/DOUBLE/BIDIRECTIONAL\" name=\"PROPERTY\"/>\n"));
  defaultPollPeriod.parse();
  BOOST_CHECK(vm.hasServerLocation());
  BOOST_CHECK(vm.getServerLocationPollPeriod() == std::chrono::milliseconds(100));
  BOOST_CHECK_EQUAL(vm.getServerLocationProperties().size(), 1);
}

/**********************************************************************************************************************/

BOOST_AUTO_TEST_CASE(testServerLocationSourcesMarkedAsUsed) {
  // The sources of the server_location properties are used process variables: they are reported by
  // getUsedVariables() and they are not imported into created properties by a global or location import.
  VariableMapper& vm = VariableMapper::getInstance();
  GeneratedXml generated("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                         "<device_server xmlns=\"https://github.com/ChimeraTK/ControlSystemAdapter-DoocsAdapter\">\n"
                         "  <is_writeable>false</is_writeable>\n"
                         "  <server_location>\n"
                         "    <property source=\"/DIRECT/DOUBLE\" name=\"PROPERTY\"/>\n"
                         "  </server_location>\n"
                         "  <location name=\"IMPORTED\">\n"
                         "    <import>/DIRECT</import>\n"
                         "  </location>\n"
                         "</device_server>\n");
  generated.parse();

  auto const& usedVariables = vm.getUsedVariables();
  BOOST_CHECK(usedVariables.find("/DIRECT/DOUBLE") != usedVariables.end());

  // The import of /DIRECT creates the properties of the location, but not one for the variable which is already
  // mapped to the server_location property.
  auto const properties = vm.getPropertiesInLocation("IMPORTED");
  BOOST_CHECK(!properties.empty());
  for(auto const& description : properties) {
    BOOST_CHECK(description->name != "DOUBLE");
  }
}

/**********************************************************************************************************************/

BOOST_AUTO_TEST_CASE(testServerLocationRelativeSourceRejected) {
  // The server_location entry has no location name, so its property elements must use absolute sources. A relative
  // source that names a root-level process variable must not be resolved against the (empty) location name.
  checkRejected(serverLocationXml("    <property source=\"DOUBLE/BIDIRECTIONAL\" name=\"PROPERTY\"/>\n"), "source");
}

/**********************************************************************************************************************/

BOOST_AUTO_TEST_CASE(testInvalidPollPeriod) {
  const std::vector<std::string> invalidPollPeriods = {"0", "-50", "abc", "12.5"};
  for(const auto& value : invalidPollPeriods) {
    checkRejected(serverLocationXmlWithAttributes("poll_period=\"" + value + "\"",
                      "    <property source=\"/DOUBLE/BIDIRECTIONAL\" name=\"PROPERTY\"/>\n"),
        "poll_period");
  }

  // a second <server_location> entry in the root node
  {
    GeneratedXml generated("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                           "<device_server xmlns=\"https://github.com/ChimeraTK/ControlSystemAdapter-DoocsAdapter\">\n"
                           "  <is_writeable>false</is_writeable>\n"
                           "  <server_location>\n"
                           "    <property source=\"/DOUBLE/BIDIRECTIONAL\" name=\"PROPERTY\"/>\n"
                           "  </server_location>\n"
                           "  <server_location/>\n"
                           "</device_server>\n");
    try {
      generated.parse();
      BOOST_ERROR("A second <server_location> entry was not rejected.");
    }
    catch(std::invalid_argument& e) {
      BOOST_CHECK(std::string(e.what()).find("server_location") != std::string::npos);
    }
  }
}

/**********************************************************************************************************************/

BOOST_AUTO_TEST_CASE(testServerLocationPropertyConfigurationRejected) {
  // A property-configuring element is rejected as a direct child of <server_location> and inside one of its property
  // children: the adapter cannot apply it to the existing property.
  static const std::vector<std::string> propertyConfiguringElements = {"has_history", "is_writeable",
      "is_writeable_source", "persist", "publish_ZMQ", "data_matching", "ignore_description_from_app",
      "macro_pulse_number_source", "description", "unit"};
  for(const auto& element : propertyConfiguringElements) {
    const std::string content = "    <" + element + ">true</" + element + ">\n";
    checkRejected(
        serverLocationXml(content + "    <property source=\"/DOUBLE/BIDIRECTIONAL\" name=\"PROPERTY\"/>\n"), element);
    checkRejected(serverLocationXml("    <property source=\"/DOUBLE/BIDIRECTIONAL\" name=\"PROPERTY\">\n      <" +
                      element + ">true</" + element + ">\n    </property>\n"),
        element);
  }

  // the spectrum sources and values are rejected inside a <D_spectrum> child
  static const std::vector<std::string> spectrumConfiguringElements = {
      "start", "increment", "startSource", "incrementSource", "numberOfBuffers"};
  for(const auto& element : spectrumConfiguringElements) {
    checkRejected(serverLocationXml("    <D_spectrum source=\"/FLOAT/FROM_DEVICE_ARRAY\" name=\"SPECTRUM\">\n      <" +
                      element + ">1</" + element + ">\n    </D_spectrum>\n"),
        element);
  }

  // unknown attributes and children on the entry and on a property child are rejected naming them
  checkRejected(serverLocationXmlWithAttributes(
                    "name=\"SERVER_LOCATION\"", "    <property source=\"/DOUBLE/BIDIRECTIONAL\" name=\"PROPERTY\"/>\n"),
      "name");
  checkRejected(serverLocationXmlWithAttributes(
                    "unknown=\"1\"", "    <property source=\"/DOUBLE/BIDIRECTIONAL\" name=\"PROPERTY\"/>\n"),
      "unknown");
  checkRejected(serverLocationXml("    <set_error statusCodeSource=\"/DOUBLE/FROM_DEVICE_SCALAR\"/>\n"), "set_error");
  checkRejected(serverLocationXml("    <unknown/>\n"), "unknown");
  checkRejected(serverLocationXmlWithAttributes(
                    "", "    <property source=\"/DOUBLE/BIDIRECTIONAL\" name=\"PROPERTY\" unknown=\"1\"/>\n"),
      "unknown");
  checkRejected(serverLocationXml("    <property source=\"/DOUBLE/BIDIRECTIONAL\" name=\"PROPERTY\">\n"
                                  "      <unknown/>\n"
                                  "    </property>\n"),
      "unknown");

  // a server-location property element without a name attribute is rejected naming the element
  checkRejected(serverLocationXml("    <property source=\"/DOUBLE/BIDIRECTIONAL\"/>\n"), "name");
  checkRejected(serverLocationXml("    <D_spectrum source=\"/FLOAT/FROM_DEVICE_ARRAY\"/>\n"), "name");
}

/**********************************************************************************************************************/

BOOST_AUTO_TEST_CASE(testServerLocationWriteableSourceRejected) {
  // A process variable mapped to a server-location property cannot be used as is_writeable_source of another
  // property: the sharing of such a process variable as is_writeable_source is not possible with an existing
  // property, and the mapping is rejected naming the process variable.
  GeneratedXml generated("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                         "<device_server xmlns=\"https://github.com/ChimeraTK/ControlSystemAdapter-DoocsAdapter\">\n"
                         "  <is_writeable>false</is_writeable>\n"
                         "  <server_location>\n"
                         "    <property source=\"/DOUBLE/BIDIRECTIONAL\" name=\"T_ZERO\"/>\n"
                         "  </server_location>\n"
                         "  <location name=\"DOUBLE\">\n"
                         "    <property source=\"/DOUBLE/TO_DEVICE_SCALAR\" name=\"TO_DEVICE_SCALAR\">\n"
                         "      <is_writeable_source>/DOUBLE/BIDIRECTIONAL</is_writeable_source>\n"
                         "    </property>\n"
                         "  </location>\n"
                         "</device_server>\n");
  try {
    generated.parse();
    BOOST_ERROR("A server-location process variable used as is_writeable_source was not rejected.");
  }
  catch(ChimeraTK::logic_error& e) {
    BOOST_CHECK(std::string(e.what()).find("/DOUBLE/BIDIRECTIONAL") != std::string::npos);
  }

  // the same is_writeable_source written relative to the location name, so it resolves to the same process variable
  // as the server-location property
  GeneratedXml relative("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                        "<device_server xmlns=\"https://github.com/ChimeraTK/ControlSystemAdapter-DoocsAdapter\">\n"
                        "  <is_writeable>false</is_writeable>\n"
                        "  <server_location>\n"
                        "    <property source=\"/DOUBLE/BIDIRECTIONAL\" name=\"T_ZERO\"/>\n"
                        "  </server_location>\n"
                        "  <location name=\"DOUBLE\">\n"
                        "    <property source=\"/DOUBLE/TO_DEVICE_SCALAR\" name=\"TO_DEVICE_SCALAR\">\n"
                        "      <is_writeable_source>BIDIRECTIONAL</is_writeable_source>\n"
                        "    </property>\n"
                        "  </location>\n"
                        "</device_server>\n");
  try {
    relative.parse();
    BOOST_ERROR("A server-location process variable used as relative is_writeable_source was not rejected.");
  }
  catch(ChimeraTK::logic_error& e) {
    BOOST_CHECK(std::string(e.what()).find("/DOUBLE/BIDIRECTIONAL") != std::string::npos);
  }
}

/**********************************************************************************************************************/
