// SPDX-FileCopyrightText: Deutsches Elektronen-Synchrotron DESY, MSK, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later
#pragma once

#include "PropertyDescription.h"

#include <ChimeraTK/RegisterPath.h>

#include <boost/any.hpp>

#include <chrono>
#include <iostream>
#include <list>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_set>

namespace xmlpp {
  class Node;
  class Element;
  class Attribute;
} // namespace xmlpp

namespace ChimeraTK {

  class VariableMapper {
   public:
    static VariableMapper& getInstance();
    void prepareOutput(const std::string& xmlFile, std::set<std::string> inputVariables);

    [[nodiscard]] std::list<std::shared_ptr<PropertyDescription>> getPropertiesInLocation(
        const std::string& location) const;
    [[nodiscard]] std::list<std::shared_ptr<PropertyDescription>> const& getAllProperties() const;
    [[nodiscard]] std::unordered_set<std::string> getAllLocations() const;

    /// Poll period of the server_location entry, default 100 ms.
    [[nodiscard]] std::chrono::milliseconds getServerLocationPollPeriod() const { return _serverLocationPollPeriod; }
    /// Whether the mapping XML has a server_location entry.
    [[nodiscard]] bool hasServerLocation() const { return _hasServerLocation; }
    /// Property descriptions of the server_location entry. Kept apart from _descriptions, so getAllLocations()
    /// never reports the server location.
    [[nodiscard]] std::list<std::shared_ptr<PropertyDescription>> const& getServerLocationProperties() const;
    [[nodiscard]] std::map<std::string, int> getLocationAndCode() const { return _inputLocationAndCode; }

    VariableMapper(VariableMapper&) = delete;
    void operator=(VariableMapper const&) = delete;

    void directImport(std::set<std::string> inputVariables);

    // empty the created mapping
    void clear();

    /// printing the map is useful for debugging
    void print(std::ostream& os = std::cout) const;

    /// Function to get a bool out of the texts
    /// true/True/TRUE/false/False/FALSE/1/0. Note on the input: we intentionally
    /// make a copy because we modify it inside.
    static bool evaluateBool(std::string txt);

    /// Loop through the sub nodes and take the string from the first non-empty
    /// which can be casted to a string-node
    static std::string getContentString(xmlpp::Node const* node);

    /// Function to convert a string into a DataConsistencyGroup::MatchingMode enum value
    static DataConsistencyGroup::MatchingMode evaluateDataMatching(const std::string& txt);

    /// Return all names of the process variables which have been mapped to the DOOCS control system.
    [[nodiscard]] const std::set<std::string>& getUsedVariables() const { return _userProcessVariables; }

    [[nodiscard]] const std::list<ErrorReportingInfo>& getErrorReportingInfos() const { return _errorReportingInfos; }

   protected:
    VariableMapper() = default;

    std::map<std::string, int> _inputLocationAndCode; // map of location and fct_code,
                                                      // from location tag of the mapping xml file
    std::set<std::string> _inputVariables;
    std::set<std::string> _userProcessVariables; // For tracing which variables are not to be imported.

    std::list<ErrorReportingInfo> _errorReportingInfos;

    void processLocationNode(xmlpp::Node const* locationNode);
    void processServerLocationNode(xmlpp::Node const* serverLocationNode);
    /// Reject a process variable mapped to a server-location property which is used as is_writeable_source of a
    /// property.
    void checkServerLocationSourcesNotWriteableSource() const;
    std::shared_ptr<PropertyDescription> processPropertyElement(
        xmlpp::Node const* propertyNode, const std::string& locationName);
    std::shared_ptr<PropertyDescription> processNode(xmlpp::Node const* propertyNode, const std::string& locationName);
    std::shared_ptr<PropertyDescription> processSpectrumNode(xmlpp::Node const* node, const std::string& locationName);
    std::shared_ptr<PropertyDescription> processImageNode(xmlpp::Node const* node, const std::string& locationName);
    std::shared_ptr<PropertyDescription> processXyNode(xmlpp::Node const* node, std::string& locationName);
    std::shared_ptr<PropertyDescription> processIfffNode(xmlpp::Node const* node, std::string& locationName);
    std::shared_ptr<PropertyDescription> processIiiiNode(xmlpp::Node const* node, std::string& locationName);
    void processSetErrorNode(xmlpp::Node const* node, std::string& locationName);
    void processImportNode(xmlpp::Node const* importNode, const std::string& importLocationName = std::string());
    void processCode(xmlpp::Element const* location, const std::string& locationName);

    void import(std::string importSource, const std::string& importLocationName, const std::string& directory = "");
    bool getHasHistoryDefault(std::string const& locationName);
    bool getIsWriteableDefault(std::string const& locationName);
    PersistConfig getPersistDefault(std::string const& locationName);

    std::string getMacroPulseNumberSourceDefault(std::string const& locationName);
    DataConsistencyGroup::MatchingMode getDataMatchingDefault(std::string const& locationName);
    bool getDescriptionFromAppDefault(std::string const& locationName);

    std::map<std::string, LocationInfo> _locationDefaults;
    PropertyAttributes _globalDefaults;

    // The created PropertyDescriptions
    std::list<std::shared_ptr<PropertyDescription>> _descriptions;

    // The PropertyDescriptions of the <server_location> entry, kept apart from _descriptions
    std::list<std::shared_ptr<PropertyDescription>> _serverLocationDescriptions;

    // _descriptions followed by _serverLocationDescriptions, handed out by getAllProperties()
    std::list<std::shared_ptr<PropertyDescription>> _allProperties;
    bool _hasServerLocation{false};
    std::chrono::milliseconds _serverLocationPollPeriod{100};

    /// An internal helper function to abbreviate the syntax
    static bool nodeIsWhitespace(const xmlpp::Node* node);

    // Check if the attribute exists (throw if not) and get it's content
    static std::string getAttributeValue(const xmlpp::Element* node, std::string const& attributeName);

    void processHistoryAndWritableAttributes(
        PropertyDescription& propertyDescription, const xmlpp::Element* propertyXmlElement);
    static void processDescriptionAttributes(
        PropertyDescription& pDesc, const xmlpp::Element* xmlEl, unsigned int allowedAxes);

    void addDescription(std::shared_ptr<PropertyDescription> const& propertyDescription);
  };

} // namespace ChimeraTK
