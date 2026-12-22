// SPDX-FileCopyrightText: Deutsches Elektronen-Synchrotron DESY, MSK, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later

#define BOOST_TEST_MODULE DoocsProcessArrayTest
// Only after defining the name include the unit test header.
#include <boost/test/included/unit_test.hpp>

#include <utility>
// #include <boost/test/test_case_template.hpp>

#include "VariableMapper.h"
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

  // a second parse calls clear(), which resets the poll period to its default
  vm.prepareOutput("variableTreeXml/serverLocationPropertyDefault.xml", generateInputVariables());
  BOOST_CHECK(vm.hasServerLocation());
  BOOST_CHECK(vm.getServerLocationPollPeriod() == std::chrono::milliseconds(100));
  BOOST_CHECK_EQUAL(vm.getServerLocationProperties().size(), 1);
}

BOOST_AUTO_TEST_CASE(testServerLocationSourcesMarkedAsUsed) {
  // The sources of the server_location properties are used process variables: they are reported by
  // getUsedVariables() and they are not imported into created properties by a global or location import.
  VariableMapper& vm = VariableMapper::getInstance();
  vm.prepareOutput("variableTreeXml/serverLocationPropertyWithImport.xml", generateInputVariables());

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

BOOST_AUTO_TEST_CASE(testServerLocationRelativeSourceRejected) {
  // The server_location entry has no location name, so its property elements must use absolute sources. A relative
  // source that names a root-level process variable must not be resolved against the (empty) location name.
  try {
    testXmlParsing("variableTreeXml/serverLocationRelativeSource.xml");
    BOOST_ERROR("testServerLocationRelativeSourceRejected did not throw as expected.");
  }
  catch(std::invalid_argument& e) {
    std::cout << " -- For manually checking the exception message for a relative source in server_location:\n      "
              << e.what() << std::endl;
  }
}

BOOST_AUTO_TEST_CASE(testInvalidPollPeriod) {
  // the CMake copy step places the files of variableTreeXml/intentionallyBroken/ flat into
  // variableTreeXml/, so the fixtures are referenced without the subdirectory here
  for(const auto* const xmlFile :
      {"variableTreeXml/serverLocationPollPeriodZero.xml", "variableTreeXml/serverLocationPollPeriodNegative.xml",
          "variableTreeXml/serverLocationPollPeriodNotNumeric.xml",
          "variableTreeXml/serverLocationPollPeriodFractional.xml", "variableTreeXml/duplicateServerLocation.xml"}) {
    try {
      testXmlParsing(xmlFile);
      BOOST_ERROR(std::string("testInvalidPollPeriod did not throw as expected for ") + xmlFile);
    }
    catch(std::invalid_argument& e) {
      std::cout << " -- For manually checking the exception message for invalid " << xmlFile << ":\n      " << e.what()
                << std::endl;
    }
  }
}

BOOST_AUTO_TEST_CASE(testServerLocationPropertyDetailsIgnored) {
  // The property-configuring elements of the PropertyDetails group are valid direct children of <server_location> as
  // the schema allows. They are accepted and parsed, but they are not applied to the existing property and do not
  // change the parsed server-location descriptions.
  VariableMapper& vm = VariableMapper::getInstance();
  vm.prepareOutput("variableTreeXml/serverLocationPropertyDetails.xml", generateInputVariables());

  BOOST_CHECK(vm.hasServerLocation());
  BOOST_CHECK(vm.getServerLocationPollPeriod() == std::chrono::milliseconds(300));
  auto const& properties = vm.getServerLocationProperties();
  BOOST_REQUIRE_EQUAL(properties.size(), 1);
  auto const& description = *properties.front();
  BOOST_CHECK_EQUAL(description.name, "PROPERTY");
  auto const* autoDescription = dynamic_cast<AutoPropertyDescription const*>(&description);
  BOOST_REQUIRE(autoDescription != nullptr);
  BOOST_CHECK_EQUAL(std::string(autoDescription->source), "/DOUBLE/BIDIRECTIONAL");
  // The PropertyDetails elements are parsed but not applied: the description keeps its default attributes
  BOOST_CHECK(description.isWriteable == false); // from the root-level <is_writeable>, not the server_location one
  BOOST_CHECK(description.hasHistory == true);   // default, the <has_history>false</has_history> is ignored
  BOOST_CHECK(description.persist == PersistConfig::ON); // default, the <persist>false</persist> is ignored
  BOOST_CHECK(description.description == std::nullopt);
}
