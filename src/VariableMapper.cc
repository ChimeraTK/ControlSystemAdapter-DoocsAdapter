// SPDX-FileCopyrightText: Deutsches Elektronen-Synchrotron DESY, MSK, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "VariableMapper.h"

#include "DoocsAdapter.h"
#include "splitStringAtFirstSlash.h"
#include "Utilities.h"

#include <ChimeraTK/RegisterPath.h>

#include <libxml++/libxml++.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <map>
#include <regex>
#include <unordered_set>
#include <utility>
#include <vector>

namespace ChimeraTK {

  /********************************************************************************************************************/

  VariableMapper& VariableMapper::getInstance() {
    static VariableMapper instance;
    return instance;
  }

  /********************************************************************************************************************/

  bool VariableMapper::nodeIsWhitespace(const xmlpp::Node* node) {
    const auto* nodeAsText = dynamic_cast<const xmlpp::TextNode*>(node);
    if(nodeAsText) {
      return nodeAsText->is_white_space();
    }
    return false;
  }

  /********************************************************************************************************************/

  void VariableMapper::processLocationNode(xmlpp::Node const* locationNode) {
    const auto* location = dynamic_cast<const xmlpp::Element*>(locationNode);
    if(!location) {
      throw std::invalid_argument("Error parsing xml file in location node.");
    }
    std::string locationName = getAttributeValue(location, "name");

    processCode(location, locationName);

    for(auto const& node : location->get_children()) {
      if(nodeIsWhitespace(node)) {
        continue;
      }
      if(dynamic_cast<xmlpp::CommentNode const*>(node)) {
        continue;
      }

      if(node->get_name() == "property" || node->get_name() == "D_spectrum" || node->get_name() == "D_imagec" ||
          node->get_name() == "D_array" || node->get_name() == "D_xy" || node->get_name() == "D_ifff" ||
          node->get_name() == "D_iiii") {
        addDescription(processPropertyElement(node, locationName));
      }
      else if(node->get_name() == "import") {
        processImportNode(node, locationName);
      }
      else if(node->get_name() == "has_history") {
        auto& locationInfo = _locationDefaults[locationName];
        locationInfo.useHasHistoryDefault = true;
        locationInfo.hasHistory = evaluateBool(getContentString(node));
      }
      else if(node->get_name() == "persist") {
        auto& locationInfo = _locationDefaults[locationName];
        locationInfo.usePersistDefault = true;
        locationInfo.persist = PersistConfig(getContentString(node));
      }
      else if(node->get_name() == "is_writeable") {
        auto& locationInfo = _locationDefaults[locationName];
        locationInfo.useIsWriteableDefault = true;
        locationInfo.isWriteable = evaluateBool(getContentString(node));
      }
      else if(node->get_name() == "macro_pulse_number_source") {
        auto& locationInfo = _locationDefaults[locationName];
        locationInfo.useMacroPulseNumberSourceDefault = true;
        locationInfo.macroPulseNumberSource = getContentString(node);
      }
      else if(node->get_name() == "data_matching") {
        auto& locationInfo = _locationDefaults[locationName];
        locationInfo.useDataMatchingDefault = true;
        locationInfo.dataMatching = evaluateDataMatching(getContentString(node));
      }
      else if(node->get_name() == "ignore_description_from_app") {
        auto& locationInfo = _locationDefaults[locationName];
        locationInfo.useDescriptionFromAppDefault = true;
        auto s = getContentString(node);
        // if no content, default true
        locationInfo.descriptionFromApp = s.empty() ? false : not evaluateBool(getContentString(node));
      }
      else if(node->get_name() == "set_error") {
        processSetErrorNode(node, locationName);
      }
      else {
        throw std::invalid_argument(std::string("Error parsing xml file in location ") + locationName +
            ": Unknown node '" + node->get_name() + "'");
      }
    }
  }

  /********************************************************************************************************************/

  std::shared_ptr<PropertyDescription> VariableMapper::processPropertyElement(
      xmlpp::Node const* propertyNode, const std::string& locationName) {
    std::string locationNameCopy = locationName;
    if(propertyNode->get_name() == "property" || propertyNode->get_name() == "D_array") {
      return processNode(propertyNode, locationName);
    }
    if(propertyNode->get_name() == "D_spectrum") {
      return processSpectrumNode(propertyNode, locationName);
    }
    if(propertyNode->get_name() == "D_imagec") {
      return processImageNode(propertyNode, locationName);
    }
    if(propertyNode->get_name() == "D_xy") {
      return processXyNode(propertyNode, locationNameCopy);
    }
    if(propertyNode->get_name() == "D_ifff") {
      return processIfffNode(propertyNode, locationNameCopy);
    }
    if(propertyNode->get_name() == "D_iiii") {
      return processIiiiNode(propertyNode, locationNameCopy);
    }
    throw std::invalid_argument(std::string("Error parsing xml file in location ") + locationName + ": Unknown node '" +
        propertyNode->get_name() + "'");
  }

  /********************************************************************************************************************/

  void VariableMapper::processServerLocationNode(xmlpp::Node const* serverLocationNode) {
    const auto* serverLocation = dynamic_cast<const xmlpp::Element*>(serverLocationNode);
    if(!serverLocation) {
      throw std::invalid_argument("Error parsing xml file in server_location node.");
    }
    if(_hasServerLocation) {
      throw std::invalid_argument(
          "Error parsing xml file: only one <server_location> entry is allowed in the root node.");
    }
    _hasServerLocation = true;

    // the entry has no name attribute and only the poll_period attribute; every other attribute is rejected
    for(auto const* attribute : serverLocation->get_attributes()) {
      if(attribute->get_name() != "poll_period") {
        throw std::invalid_argument(std::string("Error parsing xml file in server_location node: Unknown attribute '") +
            attribute->get_name() + "'.");
      }
    }

    auto* pollPeriodAttribute = serverLocation->get_attribute("poll_period");
    if(pollPeriodAttribute) {
      const std::string value = pollPeriodAttribute->get_value();
      const bool isDecimalDigits =
          !value.empty() && std::ranges::all_of(value, [](unsigned char c) { return std::isdigit(c) != 0; });
      if(!isDecimalDigits) {
        throw std::invalid_argument(
            "Error parsing xml file in server_location node: invalid poll_period '" + value + "'.");
      }
      int64_t pollPeriod = 0;
      try {
        pollPeriod = std::stoll(value);
      }
      catch(std::out_of_range&) {
        throw std::invalid_argument(
            "Error parsing xml file in server_location node: invalid poll_period '" + value + "'.");
      }
      if(pollPeriod <= 0) {
        throw std::invalid_argument(
            "Error parsing xml file in server_location node: poll_period must be positive, got '" + value + "'.");
      }
      _serverLocationPollPeriod = std::chrono::milliseconds(pollPeriod);
    }

    // The server location entry has no location name, so its property elements must use absolute sources. They must
    // also carry a name, which is the name of the existing DOOCS property.
    static const std::map<std::string, std::vector<std::string>> sourceAttributes = {{"property", {"source"}},
        {"D_array", {"source"}}, {"D_spectrum", {"source"}}, {"D_imagec", {"source"}},
        {"D_xy", {"x_source", "y_source"}}, {"D_ifff", {"i1_source", "f1_source", "f2_source", "f3_source"}},
        {"D_iiii", {"source"}}};

    // elements configuring a created property (the PropertyDetails group of the schema), the property description
    // elements and the spectrum sources and values; the adapter cannot apply them to an existing property
    static const std::unordered_set<std::string> propertyConfiguringElements = {"has_history", "is_writeable",
        "is_writeable_source", "persist", "publish_ZMQ", "macro_pulse_number_source", "data_matching",
        "ignore_description_from_app", "description", "unit", "startSource", "incrementSource", "start", "increment",
        "numberOfBuffers"};

    for(auto const& node : serverLocation->get_children()) {
      if(nodeIsWhitespace(node)) {
        continue;
      }
      if(dynamic_cast<xmlpp::CommentNode const*>(node)) {
        continue;
      }
      if(propertyConfiguringElements.contains(node->get_name())) {
        throw std::invalid_argument(std::string("Error parsing xml file in server_location node: the element '") +
            node->get_name() + "' is not allowed in a server_location entry.");
      }
      auto const sourceAttributeIterator = sourceAttributes.find(node->get_name());
      if(sourceAttributeIterator == sourceAttributes.end()) {
        throw std::invalid_argument(
            std::string("Error parsing xml file in server_location node: Unknown node '") + node->get_name() + "'");
      }
      const auto* propertyElement = dynamic_cast<const xmlpp::Element*>(node);
      if(!propertyElement) {
        throw std::invalid_argument("Error parsing xml file in server_location node: Node is not an element node.");
      }
      // only the source attributes, the mandatory name and (for the auto property and the array) the type attribute
      // are allowed; any other attribute is rejected naming it
      std::unordered_set<std::string> allowedAttributes(
          sourceAttributeIterator->second.begin(), sourceAttributeIterator->second.end());
      allowedAttributes.insert("name");
      if(node->get_name() == "property" || node->get_name() == "D_array") {
        allowedAttributes.insert("type");
      }
      for(auto const* attribute : propertyElement->get_attributes()) {
        if(!allowedAttributes.contains(attribute->get_name())) {
          throw std::invalid_argument(
              std::string("Error parsing xml file in server_location node: Unknown attribute '") +
              attribute->get_name() + "' on '" + node->get_name() + "'.");
        }
      }
      for(auto const& attributeName : sourceAttributeIterator->second) {
        const std::string source = getAttributeValue(propertyElement, attributeName);
        if(source.empty() || source[0] != '/') {
          throw std::invalid_argument(std::string("Error parsing xml file in server_location node: the ") +
              attributeName + " attribute of '" + node->get_name() + "' must be an absolute path, got '" + source +
              "'.");
        }
      }
      const std::string name = getAttributeValue(propertyElement, "name");
      if(name.empty()) {
        throw std::invalid_argument(std::string("Error parsing xml file in server_location node: the element '") +
            node->get_name() + "' has no name attribute.");
      }
      // the property children of a server-location property configure a created property, which the adapter cannot
      // apply to the existing property either
      for(auto const& childNode : propertyElement->get_children()) {
        if(nodeIsWhitespace(childNode) || dynamic_cast<xmlpp::CommentNode const*>(childNode)) {
          continue;
        }
        if(propertyConfiguringElements.contains(childNode->get_name())) {
          throw std::invalid_argument(std::string("Error parsing xml file in server_location node: the element '") +
              childNode->get_name() + "' is not allowed in a server_location entry.");
        }
        throw std::invalid_argument(std::string("Error parsing xml file in server_location node: Unknown node '") +
            childNode->get_name() + "'.");
      }
      auto description = processPropertyElement(node, "");
      _serverLocationDescriptions.push_back(description);
      _allProperties.push_back(description);
      for(const auto& source : description->getSources()) {
        _userProcessVariables.insert(source);
      }
    }
  }

  /********************************************************************************************************************/

  void VariableMapper::checkServerLocationSourcesNotWriteableSource() const {
    // The write-only is_writeable_source mechanism notifies the writing property when another property writes the
    // source PV. A server-location property is not a PropertyBase, so it cannot be the caller.
    for(const auto& serverLocationDescription : _serverLocationDescriptions) {
      for(const auto& source : serverLocationDescription->getPayloadDataSources()) {
        for(const auto& description : _allProperties) {
          if(description == serverLocationDescription || description->isWriteableSource.empty()) {
            continue;
          }
          if(getAbsoluteSource(description->isWriteableSource, description->location) == source) {
            throw ChimeraTK::logic_error("The process variable '" + source +
                "' is mapped to a server-location property and cannot be used as is_writeable_source of property '" +
                description->location + "/" + description->name + "'.");
          }
        }
      }
    }
  }

  /********************************************************************************************************************/

  std::string determineName(const xmlpp::Element* property, std::string source) {
    const xmlpp::Attribute* nameAttribute = property->get_attribute("name");
    // if a name is given in xml take it
    if(nameAttribute) {
      return nameAttribute->get_value();
    }
    // auto-determine the name from the source
    ///@todo FIXME: use register path to do the slash and replace fiddling
    std::string name;
    if(source[0] == '/') {
      name = source.substr(1);
    }
    else {
      name = source;
    }
    // replace / with . in name
    return std::regex_replace(name, std::regex("/"), ".");
  }

  /********************************************************************************************************************/

  void VariableMapper::processHistoryAndWritableAttributes(
      PropertyDescription& propertyDescription, const xmlpp::Element* propertyXmlElement) {
    std::string& locationName = propertyDescription.location;
    auto hasHistoryNodes = propertyXmlElement->get_children("has_history");
    if(!hasHistoryNodes.empty()) {
      propertyDescription.hasHistory = evaluateBool(getContentString(hasHistoryNodes.front()));
    }
    else {
      propertyDescription.hasHistory = getHasHistoryDefault(locationName);
    }

    auto persistNodes = propertyXmlElement->get_children("persist");
    if(!persistNodes.empty()) {
      propertyDescription.persist = PersistConfig(getContentString(persistNodes.front()));
    }
    else {
      propertyDescription.persist = _locationDefaults[locationName].persist;
    }

    auto isWriteableNodes = propertyXmlElement->get_children("is_writeable");
    if(!isWriteableNodes.empty()) {
      propertyDescription.isWriteable = evaluateBool(getContentString(isWriteableNodes.front()));
    }
    else {
      propertyDescription.isWriteable = getIsWriteableDefault(locationName);
    }
    // property can only be writeable if all payload data sources are writeable
    if(propertyDescription.isWriteable) {
      for(const auto& payloadSources : propertyDescription.getPayloadDataSources()) {
        if(!doocsAdapter.getControlSystemPVManager()->getProcessVariable(payloadSources)->isWriteable()) {
          propertyDescription.isWriteable = false;
          break;
        }
      }
    }

    auto isWriteableSourceNodes = propertyXmlElement->get_children("is_writeable_source");
    if(!isWriteableSourceNodes.empty()) {
      propertyDescription.isWriteableSource = getContentString(isWriteableSourceNodes.front());
    }

    auto publishZeroMQ = propertyXmlElement->get_children("publish_ZMQ");
    if(!publishZeroMQ.empty()) {
      propertyDescription.publishZMQ = evaluateBool(getContentString(publishZeroMQ.front()));
    }
    else {
      propertyDescription.publishZMQ = false;
    }

    auto macroPulseNumberSource = propertyXmlElement->get_children("macro_pulse_number_source");
    if(!macroPulseNumberSource.empty()) {
      propertyDescription.macroPulseNumberSource = getContentString(macroPulseNumberSource.front());
    }
    else {
      propertyDescription.macroPulseNumberSource = getMacroPulseNumberSourceDefault(locationName);
    }

    auto dataMatching = propertyXmlElement->get_children("data_matching");
    if(!dataMatching.empty()) {
      propertyDescription.dataMatching = evaluateDataMatching(getContentString(dataMatching.front()));
    }
    else {
      propertyDescription.dataMatching = getDataMatchingDefault(locationName);
    }

    auto ignoreDescriptionFromApp = propertyXmlElement->get_children("ignore_description_from_app");
    if(!ignoreDescriptionFromApp.empty()) {
      auto s = getContentString(ignoreDescriptionFromApp.front());
      // if no content, default true
      propertyDescription.descriptionFromApp = s.empty() ? false : not evaluateBool(s);
    }
    else {
      propertyDescription.descriptionFromApp = getDescriptionFromAppDefault(locationName);
    }
  }

  /********************************************************************************************************************/

  void VariableMapper::addDescription(std::shared_ptr<PropertyDescription> const& propertyDescription) {
    _descriptions.push_back(propertyDescription);
    _allProperties.push_back(propertyDescription);
    for(const auto& source : propertyDescription->getSources()) {
      _userProcessVariables.insert(getAbsoluteSource(source, propertyDescription->location));
    }
  }

  /********************************************************************************************************************/

  xmlpp::Element const* asXmlElement(xmlpp::Node const* node) {
    const auto* element = dynamic_cast<const xmlpp::Element*>(node);
    if(!element) {
      throw std::invalid_argument("Error parsing xml file: Node is not an element node: " + node->get_name());
    }
    return element;
  }

  /********************************************************************************************************************/

  std::shared_ptr<PropertyDescription> VariableMapper::processNode(
      xmlpp::Node const* propertyNode, const std::string& locationName) {
    const auto* property = asXmlElement(propertyNode);

    std::string source = getAttributeValue(property, "source");
    std::string name = determineName(property, source);

    const xmlpp::Attribute* typeAttribute = property->get_attribute("type");
    std::map<std::string, AutoPropertyDescription::DataType> dataTypeMap(
        {{"auto", AutoPropertyDescription::DataType::Auto}, {"byte", AutoPropertyDescription::DataType::Byte},
            {"short", AutoPropertyDescription::DataType::Short}, {"int", AutoPropertyDescription::DataType::Int},
            {"long", AutoPropertyDescription::DataType::Long}, {"float", AutoPropertyDescription::DataType::Float},
            {"double", AutoPropertyDescription::DataType::Double}, {"bool", AutoPropertyDescription::DataType::Bool}});

    auto type = AutoPropertyDescription::DataType::Auto;

    if(typeAttribute) {
      try {
        type = dataTypeMap.at(typeAttribute->get_value());
      }
      catch(std::out_of_range&) {
        throw ChimeraTK::logic_error("Unknown type attribute in line " + std::to_string(property->get_line()) + ": " +
            typeAttribute->get_value());
      }
    }

    std::string absoluteSource = getAbsoluteSource(source, locationName);

    // prepare the property description
    auto autoPropertyDescription = std::make_shared<AutoPropertyDescription>(absoluteSource, locationName, name, type);

    processHistoryAndWritableAttributes(*autoPropertyDescription, property);
    processDescriptionAttributes(*autoPropertyDescription, property, 1);

    return autoPropertyDescription;
  }

  /********************************************************************************************************************/

  void VariableMapper::processDescriptionAttributes(
      PropertyDescription& pDesc, const xmlpp::Element* xmlEl, unsigned allowedAxes) {
    const auto* descriptionNode = xmlEl->get_first_child("description");
    if(descriptionNode != nullptr) {
      pDesc.description = getContentString(descriptionNode);
    }

    assert(allowedAxes <= 2);
    if(allowedAxes == 0) {
      return;
    }
    auto unitNodes = xmlEl->get_children("unit");
    for(auto* const unit : unitNodes) {
      const auto* unitElement = asXmlElement(unit);
      std::string axis = "y";
      try {
        axis = getAttributeValue(unitElement, "axis");
      }
      catch(std::invalid_argument&) {
      }
      if(allowedAxes == 1) {
        if(axis != "y") {
          throw std::invalid_argument(R"(Unsupported axis name, must be "y" or unset: )" + axis);
        }
      }
      else if(allowedAxes == 2) {
        if(axis != "x" && axis != "y") {
          throw std::invalid_argument(
              R"(Unsupported axis name, must be "x" or "y" (if unset, defaults to "y"):)" + axis);
        }
      }

      std::string label;
      if(not unit->get_children().empty()) {
        label = getContentString(unit);
      }

      char axKey = axis[0];
      pDesc.axes[axKey].label = label;
      try {
        pDesc.axes[axKey].logarithmic = std::stoi(getAttributeValue(unitElement, "logarithmic"));
      }
      catch(std::invalid_argument&) {
      }

      try {
        pDesc.axes[axKey].start = std::stof(getAttributeValue(unitElement, "start"));
      }
      catch(std::invalid_argument&) {
      }

      try {
        pDesc.axes[axKey].stop = std::stof(getAttributeValue(unitElement, "stop"));
      }
      catch(std::invalid_argument&) {
      }
    }
  };

  /********************************************************************************************************************/

  std::shared_ptr<PropertyDescription> VariableMapper::processSpectrumNode(
      xmlpp::Node const* node, const std::string& locationName) {
    const auto* spectrumXml = asXmlElement(node);

    // the "main source" of a spectrum
    std::string source = getAttributeValue(spectrumXml, "source");
    std::string name = determineName(spectrumXml, source);
    std::string absoluteSource = getAbsoluteSource(source, locationName);

    // prepare the property description
    auto spectrumDescription = std::make_shared<SpectrumDescription>(absoluteSource, locationName, name);

    processHistoryAndWritableAttributes(*spectrumDescription, spectrumXml);

    auto startNodes = spectrumXml->get_children("start");
    if(!startNodes.empty()) {
      spectrumDescription->start = std::stof(getContentString(startNodes.front()));
    }
    auto incrementNodes = spectrumXml->get_children("increment");
    if(!incrementNodes.empty()) {
      spectrumDescription->increment = std::stof(getContentString(incrementNodes.front()));
    }
    auto startSourceNodes = spectrumXml->get_children("startSource");
    if(!startSourceNodes.empty()) {
      auto startSource = getContentString(startSourceNodes.front());
      spectrumDescription->startSource = startSource;
    }
    auto incrementSourceNodes = spectrumXml->get_children("incrementSource");
    if(!incrementSourceNodes.empty()) {
      auto incrementSource = getContentString(incrementSourceNodes.front());
      spectrumDescription->incrementSource = incrementSource;
    }
    auto numberOfBuffersNodes = spectrumXml->get_children("numberOfBuffers");
    if(!numberOfBuffersNodes.empty()) {
      auto numberOfBuffers = getContentString(numberOfBuffersNodes.front());
      spectrumDescription->numberOfBuffers = std::stoi(numberOfBuffers);
    }

    processDescriptionAttributes(*spectrumDescription, spectrumXml, 2);
    return spectrumDescription;
  }

  /********************************************************************************************************************/

  std::shared_ptr<PropertyDescription> VariableMapper::processImageNode(
      xmlpp::Node const* node, const std::string& locationName) {
    const auto* xmlEl = asXmlElement(node);

    std::string source = getAttributeValue(xmlEl, "source");
    std::string name = determineName(xmlEl, source);
    std::string absoluteSource = getAbsoluteSource(source, locationName);

    // prepare the property description
    auto imageDescription = std::make_shared<ImageDescription>(absoluteSource, locationName, name);
    processHistoryAndWritableAttributes(*imageDescription, xmlEl);

    processDescriptionAttributes(*imageDescription, xmlEl, 0);
    return imageDescription;
  }

  /********************************************************************************************************************/

  std::shared_ptr<PropertyDescription> VariableMapper::processXyNode(
      xmlpp::Node const* node, std::string& locationName) {
    const auto* xyXml = asXmlElement(node);

    auto xSource = getAttributeValue(xyXml, "x_source");
    auto ySource = getAttributeValue(xyXml, "y_source");
    auto name = determineName(xyXml, xSource + "_" + ySource);
    auto xAbsoluteSource = getAbsoluteSource(xSource, locationName);
    auto yAbsoluteSource = getAbsoluteSource(ySource, locationName);

    auto xyDescription = std::make_shared<XyDescription>(xAbsoluteSource, yAbsoluteSource, locationName, name, false);
    processHistoryAndWritableAttributes(*xyDescription, xyXml);

    processDescriptionAttributes(*xyDescription, xyXml, 2);
    return xyDescription;
  }

  /********************************************************************************************************************/

  std::shared_ptr<PropertyDescription> VariableMapper::processIfffNode(
      xmlpp::Node const* node, std::string& locationName) {
    const auto* ifffXml = asXmlElement(node);

    auto i1Source = getAttributeValue(ifffXml, "i1_source");
    auto f1Source = getAttributeValue(ifffXml, "f1_source");
    auto f2Source = getAttributeValue(ifffXml, "f2_source");
    auto f3Source = getAttributeValue(ifffXml, "f3_source");
    auto name = getAttributeValue(ifffXml, "name");

    auto ifffDescription =
        std::make_shared<IfffDescription>(i1Source, f1Source, f2Source, f3Source, locationName, name);
    processHistoryAndWritableAttributes(*ifffDescription, ifffXml);
    // For D_ifff no meaningful description/unit can be derived from the process variables
    ifffDescription->descriptionFromApp = false;
    processDescriptionAttributes(*ifffDescription, ifffXml, 1);

    return ifffDescription;
  }

  /********************************************************************************************************************/

  std::shared_ptr<PropertyDescription> VariableMapper::processIiiiNode(
      xmlpp::Node const* node, std::string& locationName) {
    const auto* iiiiXml = asXmlElement(node);

    auto source = getAttributeValue(iiiiXml, "source");
    auto name = getAttributeValue(iiiiXml, "name");

    auto iiiiDescription = std::make_shared<IiiiDescription>(source, locationName, name);
    processHistoryAndWritableAttributes(*iiiiDescription, iiiiXml);
    // For D_iiii no meaningful description/unit can be derived from the process variables
    iiiiDescription->descriptionFromApp = false;
    processDescriptionAttributes(*iiiiDescription, iiiiXml, 1);

    return iiiiDescription;
  }

  /********************************************************************************************************************/

  void VariableMapper::processSetErrorNode(xmlpp::Node const* node, std::string& locationName) {
    for(auto const& errRepInfo : _errorReportingInfos) {
      if(errRepInfo.targetLocation == locationName) {
        throw std::invalid_argument(std::string("Error parsing xml file in location ") + locationName +
            ": tag <set_error> is allowed only once per location.");
      }
    }
    ErrorReportingInfo errInfo;
    errInfo.targetLocation = locationName;

    const auto* setErrorXml = asXmlElement(node);
    std::string s = getAttributeValue(setErrorXml, "statusCodeSource");
    errInfo.statusCodeSource = s;
    // matching status message source is found automatically by naming convention - if it exists
    errInfo.statusStringSource = s + "_message";
    _userProcessVariables.insert(s);
    if(_inputVariables.find(errInfo.statusStringSource) != _inputVariables.end()) {
      _userProcessVariables.insert(errInfo.statusStringSource);
    }
    _errorReportingInfos.push_back(errInfo);
  }

  /********************************************************************************************************************/

  void VariableMapper::processImportNode(xmlpp::Node const* importNode, const std::string& importLocationName) {
    const auto* importElement = dynamic_cast<const xmlpp::Element*>(importNode);
    std::string directory;
    if(importElement) {
      // look for a directory attribute
      const xmlpp::Attribute* directoryAttribute = importElement->get_attribute("directory");
      if(directoryAttribute) {
        directory = directoryAttribute->get_value();
      }
    }

    for(auto const& node : importNode->get_children()) {
      const auto* nodeAsText = dynamic_cast<const xmlpp::TextNode*>(node);
      std::string importSource = nodeAsText->get_content();
      import(importSource, importLocationName, directory);
    }
  }

  /********************************************************************************************************************/

  void VariableMapper::import(
      std::string importSource, const std::string& importLocationName, const std::string& directory) {
    // a slash will be added after the source, so we make the source empty for an
    // import of everything
    if(importSource == "/") {
      importSource = "";
    }

    // loop source tree, cut beginning, replace / with _ and add a property
    for(auto const& processVariable : _inputVariables) {
      if(_userProcessVariables.find(processVariable) != _userProcessVariables.end()) {
        continue;
      }

      if(processVariable.find(importSource + "/") == 0) {
        // processVariable starts with wanted source
        auto nameSource = processVariable.substr(importSource.size() + 1); // add the slash to be removed
        // we use the register path because it removes duplicate separators and
        // allows to use . as separator to replace all / with .
        ChimeraTK::RegisterPath propertyName;
        std::string locationName;
        if(importLocationName.empty()) {
          // a global import, try to get the location name from the source
          auto locationAndPropertyName = splitStringAtFirstSlash(nameSource);
          locationName = locationAndPropertyName.first;
          propertyName = locationAndPropertyName.second;
          if(locationName.empty()) {
            throw ChimeraTK::logic_error(std::string("Invalid XML content in global import of ") +
                (importSource.empty() ? "/" : importSource) + ":  Cannot create location name from '" + nameSource +
                "', one hierarchy level is missing.");
          }
          // convenience for the user: You get an error message is you try a
          // global import with directory (in case you did not validate your xml
          // against the schema).
          if(!directory.empty()) {
            throw ChimeraTK::logic_error(std::string("Invalid XML content in global import of ") +
                (importSource.empty() ? "/" : importSource) + ":  You cannot have a directory in a global import.");
          }
        }
        else {
          // import into a location, we know the location name.
          // add the directory first, then add the name source property
          propertyName /= directory;
          propertyName /= nameSource;
          locationName = importLocationName;
        }

        // get the property name with . instead of /
        propertyName.setAltSeparator(".");
        auto autoPropertyDescription = std::make_shared<AutoPropertyDescription>(
            processVariable, locationName, propertyName.getWithAltSeparator());

        // we are importing, so all properties get the intended defaults (not
        // individual settings)
        autoPropertyDescription->hasHistory = getHasHistoryDefault(locationName);
        autoPropertyDescription->isWriteable = getIsWriteableDefault(locationName);
        autoPropertyDescription->persist = getPersistDefault(locationName);
        autoPropertyDescription->macroPulseNumberSource = getMacroPulseNumberSourceDefault(locationName);
        autoPropertyDescription->dataMatching = getDataMatchingDefault(locationName);
        autoPropertyDescription->descriptionFromApp = getDescriptionFromAppDefault(locationName);

        addDescription(autoPropertyDescription);
      }
    }
  }

  /********************************************************************************************************************/

  void VariableMapper::processCode(xmlpp::Element const* location, const std::string& locationName) {
    // If the the code is set in the location tag of the mapping xml file,
    // this function adds the location and fct_code to a map _inputLocationAndCode.
    // It throws an exception if the code is not an integer. The code must be greater than 1,
    // because 1 is reserved for the server. And the code must be consistent.
    auto* locationCodeAttribute = location->get_attribute("code");
    if(locationCodeAttribute) {
      int locationCode = 0;
      try {
        locationCode = std::stoi(locationCodeAttribute->get_value());
      }
      catch(std::invalid_argument&) {
        throw std::invalid_argument(std::string("Error parsing xml file in location ") + locationName +
            ": Unknown code '" + locationCodeAttribute->get_value() + "'");
      }
      if(locationCode != 10) {
        throw std::invalid_argument(std::string("Error parsing xml file in location ") + locationName + ": code '" +
            locationCodeAttribute->get_value() + "' must be always equal to 10 now (or just left out), sorry!");
      }

      auto result = _inputLocationAndCode.insert(std::pair<std::string, int>(locationName, locationCode));
      if(!result.second) {                         // test if pair is already in map
        if(result.first->second != locationCode) { // and test if code is the same like before
          // maybe an exception is too much and a warning is enough?
          throw std::invalid_argument(std::string("Error parsing xml file in location ") + locationName + ": code '" +
              std::to_string(locationCode) + "' must be consistent with location code before '" +
              std::to_string(result.first->second) + "'");
        }
      }
    }
  }

  /********************************************************************************************************************/

  void VariableMapper::prepareOutput(const std::string& xmlFile, std::set<std::string> inputVariables) {
    clear();
    _inputVariables = std::move(inputVariables);

    xmlpp::DomParser parser;
    //    parser.set_validate();
    parser.set_substitute_entities(); // We just want the text to be
                                      // resolved/unescaped automatically.
    parser.parse_file(xmlFile);

    if(parser) {
      // Walk the tree:
      const xmlpp::Node* rootNode = parser.get_document()->get_root_node(); // deleted by DomParser.

      for(auto const& mainNode : rootNode->get_children()) {
        if(nodeIsWhitespace(mainNode)) {
          continue;
        }
        if(dynamic_cast<xmlpp::CommentNode const*>(mainNode)) {
          continue;
        }

        if(mainNode->get_name() == "location") {
          processLocationNode(mainNode);
        }
        else if(mainNode->get_name() == "server_location") {
          processServerLocationNode(mainNode);
        }
        else if(mainNode->get_name() == "import") {
          processImportNode(mainNode);
        }
        else if(mainNode->get_name() == "has_history") {
          _globalDefaults.hasHistory = evaluateBool(getContentString(mainNode));
        }
        else if(mainNode->get_name() == "is_writeable") {
          _globalDefaults.isWriteable = evaluateBool(getContentString(mainNode));
        }
        else if(mainNode->get_name() == "persist") {
          _globalDefaults.persist = PersistConfig(getContentString(mainNode));
        }
        else if(mainNode->get_name() == "macro_pulse_number_source") {
          _globalDefaults.macroPulseNumberSource = getContentString(mainNode);
        }
        else if(mainNode->get_name() == "data_matching") {
          _globalDefaults.dataMatching = evaluateDataMatching(getContentString(mainNode));
        }
        else if(mainNode->get_name() == "ignore_description_from_app") {
          auto s = getContentString(mainNode);
          // if no content, default true
          _globalDefaults.descriptionFromApp = s.empty() ? false : not evaluateBool(s);
        }
        else {
          throw std::invalid_argument(
              std::string("Error parsing xml file ") + xmlFile + ": Unknown node '" + mainNode->get_name() + "'");
        }
      }
    }
    else {
      throw std::invalid_argument(std::string("Error parsing xml file ") + xmlFile + ". No document produced.");
    }
    checkServerLocationSourcesNotWriteableSource();
  }

  /********************************************************************************************************************/

  std::list<std::shared_ptr<PropertyDescription>> const& VariableMapper::getAllProperties() const {
    return _allProperties;
  }

  /********************************************************************************************************************/

  std::list<std::shared_ptr<PropertyDescription>> const& VariableMapper::getServerLocationProperties() const {
    return _serverLocationDescriptions;
  }

  /********************************************************************************************************************/

  std::list<std::shared_ptr<PropertyDescription>> VariableMapper::getPropertiesInLocation(
      const std::string& location) const {
    std::list<std::shared_ptr<PropertyDescription>> output;

    for(auto const& variable : _descriptions) {
      if(variable->location == location) {
        (void)output.push_back(variable);
      }
    }
    return output;
  }

  /********************************************************************************************************************/

  std::unordered_set<std::string> VariableMapper::getAllLocations() const {
    std::unordered_set<std::string> result;
    for(auto const& variable : _descriptions) {
      result.insert(variable->location);
    }
    return result;
  }

  /********************************************************************************************************************/

  void VariableMapper::directImport(std::set<std::string> inputVariables) {
    clear();
    _inputVariables = std::move(inputVariables);
    import("/",
        ""); // import from /, create location names from first level of the tree
  }

  /********************************************************************************************************************/

  void VariableMapper::clear() {
    _inputVariables.clear();
    _userProcessVariables.clear();
    _locationDefaults.clear();
    _globalDefaults = PropertyAttributes();
    _descriptions.clear();
    _serverLocationDescriptions.clear();
    _allProperties.clear();
    _hasServerLocation = false;
    _serverLocationPollPeriod = std::chrono::milliseconds(100);
  }

  /********************************************************************************************************************/

  /// printing the map is useful for debugging
  void VariableMapper::print(std::ostream& os) const {
    os << "====== VariableMapper =====" << std::endl;
    for(const auto& description : _descriptions) {
      description->print(os);
    }
    if(_hasServerLocation) {
      os << "======= Server Location (poll period " << _serverLocationPollPeriod.count() << " ms) =======" << std::endl;
      for(const auto& description : _serverLocationDescriptions) {
        description->print(os);
      }
    }
    os << "======= Mapping End =======" << std::endl;
  }

  /********************************************************************************************************************/

  bool VariableMapper::evaluateBool(std::string txt) {
    transform(txt.begin(), txt.end(), txt.begin(), ::tolower);
    if(txt == "false" or txt == "0") {
      return false;
    }
    if(txt == "true" or txt == "1") {
      return true;
    }
    throw std::invalid_argument(std::string("Error parsing xml file: could not convert to bool: ") + txt);
  }

  /********************************************************************************************************************/

  DataConsistencyGroup::MatchingMode VariableMapper::evaluateDataMatching(const std::string& txt) {
    DataConsistencyGroup::MatchingMode dataMatching;
    if(txt == "exact") {
      dataMatching = DataConsistencyGroup::MatchingMode::exact;
    }
    else if(txt == "none") {
      dataMatching = DataConsistencyGroup::MatchingMode::none;
    }
    else if(txt == "historized") {
      dataMatching = DataConsistencyGroup::MatchingMode::historized;
    }
    else {
      throw std::invalid_argument("Unknown data matching mode specified in xml file: " + txt);
    }
    return dataMatching;
  }

  /********************************************************************************************************************/

  std::string VariableMapper::getContentString(xmlpp::Node const* node) {
    for(auto const& subNode : node->get_children()) {
      const auto* nodeAsText = dynamic_cast<const xmlpp::TextNode*>(subNode);
      if(nodeAsText) {
        if(nodeAsText->is_white_space()) {
          continue;
        }
        return nodeAsText->get_content();
      }
    }
    // No TextNode found: empty string
    return "";
  }

  /********************************************************************************************************************/

  bool VariableMapper::getHasHistoryDefault(std::string const& locationName) {
    // if there is no default setting for the location, we will get the "default
    // default" which has useHasHistoryDefault disabled which is auto-generated by
    // the [] operator
    auto locationInfo = _locationDefaults[locationName];
    if(locationInfo.useHasHistoryDefault) {
      return locationInfo.hasHistory;
    }
    return _globalDefaults.hasHistory;
  }

  /********************************************************************************************************************/

  bool VariableMapper::getIsWriteableDefault(std::string const& locationName) {
    // if there is no default setting for the location, we will get the "default
    // default" which has useIsWriteableDefault disabled which is auto-generated
    // by the [] operator
    auto locationInfo = _locationDefaults[locationName];
    if(locationInfo.useIsWriteableDefault) {
      return locationInfo.isWriteable;
    }
    return _globalDefaults.isWriteable;
  }

  PersistConfig VariableMapper::getPersistDefault(std::string const& locationName) {
    auto locationInfo = _locationDefaults[locationName];
    if(locationInfo.usePersistDefault) {
      return locationInfo.persist;
    }
    return _globalDefaults.persist;
  }

  /********************************************************************************************************************/

  std::string VariableMapper::getMacroPulseNumberSourceDefault(std::string const& locationName) {
    // if there is no default setting for the location, we will get the "default
    // default" which has useMacroPulseNumberSourceDefault disabled which is
    // auto-generated by the [] operator
    auto locationInfo = _locationDefaults[locationName];
    if(locationInfo.useMacroPulseNumberSourceDefault) {
      return locationInfo.macroPulseNumberSource;
    }
    return _globalDefaults.macroPulseNumberSource;
  }

  /********************************************************************************************************************/

  DataConsistencyGroup::MatchingMode VariableMapper::getDataMatchingDefault(std::string const& locationName) {
    // if there is no default setting for the location, we will get the "default
    // default" which has useMacroPulseNumberSourceDefault disabled which is
    // auto-generated by the [] operator
    auto locationInfo = _locationDefaults[locationName];
    if(locationInfo.useDataMatchingDefault) {
      return locationInfo.dataMatching;
    }
    return _globalDefaults.dataMatching;
  }

  /********************************************************************************************************************/

  bool VariableMapper::getDescriptionFromAppDefault(std::string const& locationName) {
    auto locationInfo = _locationDefaults[locationName];
    if(locationInfo.useDescriptionFromAppDefault) {
      return locationInfo.descriptionFromApp;
    }
    return _globalDefaults.descriptionFromApp;
  }

  /********************************************************************************************************************/

  std::string VariableMapper::getAttributeValue(const xmlpp::Element* node, std::string const& attributeName) {
    auto* attribute = node->get_attribute(attributeName);
    if(!attribute) {
      throw std::invalid_argument(
          "Error parsing xml file. Attribute '" + attributeName + "' not found in node '" + node->get_name() + "'.");
    }
    return attribute->get_value();
  }

} // namespace ChimeraTK
