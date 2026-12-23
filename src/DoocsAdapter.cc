// SPDX-FileCopyrightText: Deutsches Elektronen-Synchrotron DESY, MSK, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "DoocsAdapter.h"

#include "CSAdapterEqFct.h"
#include "DoocsUpdater.h"
#include "getAllVariableNames.h"
#include "PropertyDescription.h"
#include "ServerLocationBinding.h"
#include "VariableMapper.h"

#include <doocs/EqFctSvr.h>

#include <filesystem>

namespace ChimeraTK {

  /********************************************************************************************************************/

  std::atomic<bool> DoocsAdapter::isInitialised(false);

  static char const* XML_CONFIG_SUFFIX = "-DoocsVariableConfig.xml";

  /********************************************************************************************************************/

  DoocsAdapter::DoocsAdapter() {
    // Create the managers. We need both
    std::pair<boost::shared_ptr<ControlSystemPVManager>, boost::shared_ptr<DevicePVManager>> pvManagers =
        createPVManager();

    _controlSystemPVManager = pvManagers.first;
    _devicePVManager = pvManagers.second;

    updater = boost::make_shared<DoocsUpdater>();
  }

  /********************************************************************************************************************/

  DoocsAdapter::~DoocsAdapter() {
    // stop the polling thread and the updater thread first, so no callback can reach the binding when it is reset
    if(_serverLocationBinding) {
      _serverLocationBinding->stop();
    }
    updater->stop();
    _serverLocationBinding.reset();
  }

  /********************************************************************************************************************/

  boost::shared_ptr<DevicePVManager> const& DoocsAdapter::getDevicePVManager() const {
    return _devicePVManager;
  }

  /********************************************************************************************************************/

  boost::shared_ptr<ControlSystemPVManager> const& DoocsAdapter::getControlSystemPVManager() const {
    return _controlSystemPVManager;
  }

  /********************************************************************************************************************/

  void DoocsAdapter::waitUntilInitialised() {
    while(true) {
      if(isInitialised) {
        return;
      }
      // just sleep a bit. Use the "cheap" usleep, we don't care about precision here
      usleep(100);
    }
  }

  /********************************************************************************************************************/

  bool DoocsAdapter::checkPrintDataLossWarning(size_t counter) {
    // print first time at counter == 10 to suppress the messages spamming at startup
    if(counter < 1) {
      return false;
    }

    static std::atomic<bool> suppressDataLossWarningCached{false};
    static std::atomic<bool> suppressDataLossWarningCacheValid{false};
    if(!suppressDataLossWarningCacheValid) {
      suppressDataLossWarningCached = std::getenv("SUPPRESS_DATA_LOSS_WARNING") != nullptr;
      suppressDataLossWarningCacheValid = true;
    }
    if(suppressDataLossWarningCached) {
      return false;
    }

    if(counter < 100) {
      return counter % 10 == 0;
    }
    if(counter < 1000) {
      return counter % 100 == 0;
    }
    if(counter < 10000) {
      return counter % 1000 == 0;
    }
    if(counter < 100000) {
      return counter % 10000 == 0;
    }
    if(counter < 1000000) {
      return counter % 100000 == 0;
    }
    return counter % 1000000 == 0; // if the rate is 10Hz, this is roughly once per day
  }

  /********************************************************************************************************************/

  std::unique_ptr<doocs::Server> DoocsAdapter::createServer() {
    auto server = std::make_unique<doocs::Server>(ChimeraTK::ApplicationBase::getInstance().getName().c_str());

    server->set_init_prolog([&] { ChimeraTK::DoocsAdapter::eqInitProlog(); });
    server->set_post_init_epilog([&] { ChimeraTK::DoocsAdapter::postInitEpilog(); });
    server->set_cancel_epilog([&] { ChimeraTK::DoocsAdapter::eqCancel(); });

    // This is a work-around for not being able to create the same location type for any arbitrary location code
    // found in the conf file. It works as long as the largest code is below 10000. The registration here takes
    // around 1ms on a standard MicroTCA AMC CPU.
    // See: https://mcs-gitlab.desy.de/doocs/doocs-core-libraries/serverlib/-/issues/79
    for(int c = 2; c < 10000; ++c) {
      server->register_location_class(
          c, [=](const EqFctParameters& p) { return std::make_unique<CSAdapterEqFct>(c, p); });
    }
    // The DCM server uses the code 5522228 = 0x544334 = 'TC4', so we register it here as well. Need to remove this
    // temporary hack ASAP!
    server->register_location_class(
        5522228, [=](const EqFctParameters& p) { return std::make_unique<CSAdapterEqFct>(5522228, p); });

    // Note: We cannot go back to use eq_create(), since we have link order issues and sometimes the wrong implementation
    // might win (the default implementation from the serverlib, which terminates the server with an error message).

    return server;
  }

  /********************************************************************************************************************/

  /* eq_init_prolog is called before the locations are created, i.e. before the
   * first call to eq_create. We initialise the application, i.e. all process
   * variables are created in this function. */
  void DoocsAdapter::eqInitProlog() {
    // set the DOOCS server name to the application name
    // Create static instances for all applications cores. They must not have
    // overlapping process variable names ("location/property" must be unique).
    ChimeraTK::ApplicationBase::getInstance().setPVManager(doocsAdapter.getDevicePVManager());
    ChimeraTK::ApplicationBase::getInstance().initialise();

    // the variable manager can only be filled after we have the CS manager
    auto pvNames = ChimeraTK::getAllVariableNames(doocsAdapter.getControlSystemPVManager());

    auto xmlFileName = ChimeraTK::ApplicationBase::getInstance().getName() + XML_CONFIG_SUFFIX;

    if(std::filesystem::exists(xmlFileName)) {
      ChimeraTK::VariableMapper::getInstance().prepareOutput(xmlFileName, pvNames);
    }
    else {
      std::cerr << "WARNING: No XML file for the Doocs variable config found. Trying direct import." << std::endl;
      ChimeraTK::VariableMapper::getInstance().directImport(pvNames);
    }

    // prepare list of unmapped read variables and pass it to the Application for optimisation
    for(const auto& p : ChimeraTK::VariableMapper::getInstance().getUsedVariables()) {
      auto it = pvNames.find(p);
      if(it != pvNames.end()) {
        pvNames.erase(it);
      }
    }
    ChimeraTK::ApplicationBase::getInstance().optimiseUnmappedVariables(pvNames);

    // reverse mapping will be used to find out where we need a fan-out for a source process variable
    doocsAdapter.findReverseMapping();
  }

  /********************************************************************************************************************/

  /// Check that no process variable is mapped to more than one writable property and throw a ChimeraTK::logic_error
  /// on the first violation. Server-location property descriptions are skipped: their writability is the access
  /// mode of the existing property and is only known in postInitEpilog().
  void DoocsAdapter::checkMultiWriteMappings(
      std::list<std::shared_ptr<ChimeraTK::PropertyDescription>> const& properties,
      std::set<std::shared_ptr<ChimeraTK::PropertyDescription>> const& skippedProperties) {
    std::map<std::string, std::shared_ptr<ChimeraTK::PropertyDescription>> multiWriteDetectionMap;
    for(const auto& descr : properties) {
      if(skippedProperties.contains(descr)) {
        continue;
      }
      for(const auto& source : descr->getWriteSources()) {
        auto it = multiWriteDetectionMap.find(source);
        if(it != multiWriteDetectionMap.end()) {
          // This case is not covered. It would require some synchronisation mechanism between writeable
          // properties, which is not trivial as inconsistencies and dead locks must be avoided.
          throw ChimeraTK::logic_error(std::format("**** ERROR: Variable '{}' mapped to more than one writeable "
                                                   "property. Found mapping to '{}/{}' and '{}/{}'.",
              source, descr->location, descr->name, it->second->location, it->second->name));
        }
        multiWriteDetectionMap[source] = descr;
      }
    }
  }

  /********************************************************************************************************************/

  void DoocsAdapter::findReverseMapping() {
    std::map<std::string, std::set<std::shared_ptr<ChimeraTK::PropertyDescription>>> reverseMapping;

    // The server location properties do not exist yet: this runs in eqInitProlog(), before the DOOCS locations and
    // properties are created. Their isWriteable is the access mode of the existing property, which is set from the
    // property in postInitEpilog(), so here they count as potentially writable when deciding the membership in
    // writeableVariablesWithMultipleProperties, and the multi-write check is skipped for them; the check runs in
    // postInitEpilog() after their isWriteable is set.
    std::set<std::shared_ptr<ChimeraTK::PropertyDescription>> serverLocationProperties(
        ChimeraTK::VariableMapper::getInstance().getServerLocationProperties().begin(),
        ChimeraTK::VariableMapper::getInstance().getServerLocationProperties().end());

    for(const auto& descr : ChimeraTK::VariableMapper::getInstance().getAllProperties()) {
      for(const auto& source : descr->getSources()) {
        reverseMapping[source].insert(descr);
      }
    }
    checkMultiWriteMappings(ChimeraTK::VariableMapper::getInstance().getAllProperties(), serverLocationProperties);
    // filter the map to contain only PVs being used at least twice with at least one writable property
    for(const auto& p : reverseMapping) {
      if(!getControlSystemPVManager()->getProcessVariable(p.first)->isWriteable()) {
        // do not add PVs to the mapping which are not writeable
        continue;
      }
      if(p.second.size() < 2) {
        continue;
      }
      size_t writeableCount = 0;
      for(const auto& d : p.second) {
        auto attr = std::dynamic_pointer_cast<ChimeraTK::PropertyAttributes>(d);
        if(attr->isWriteable || serverLocationProperties.contains(d)) {
          ++writeableCount;
        }
      }
      if(writeableCount == 0) {
        continue;
      }

      // Add PVs which are used at least twice with at least one writable property to list
      assert(!writeableVariablesWithMultiplePropertiesIsFinal);
      writeableVariablesWithMultipleProperties[p.first] = {};
    }

    std::set<std::string> fanNamesFromDoocsAdapter;
    for(const auto& el : reverseMapping) {
      if(el.second.size() > 1) {
        fanNamesFromDoocsAdapter.insert(el.first);
      }
    }
    // we simply request fans for set_error sources without knowledge whether actually required
    for(const auto& errInfo : ChimeraTK::VariableMapper::getInstance().getErrorReportingInfos()) {
      fanNamesFromDoocsAdapter.insert(errInfo.statusCodeSource);
      if(errInfo.statusStringSource.length() > 1) {
        fanNamesFromDoocsAdapter.insert(errInfo.statusStringSource);
      }
    }
    updater->setPvNamesWithFan(fanNamesFromDoocsAdapter);
  }

  /********************************************************************************************************************/

  /* post_init_epilog is called after all DOOCS properties are fully initialised,
   * including any value intialisation from the config file. We start the
   * application here. It will be launched in a separate thread. */
  void DoocsAdapter::postInitEpilog() {
    // check for locations not yet created (due to missing entries in the .conf file) and create them now
    std::map<std::string, int> locMap = ChimeraTK::VariableMapper::getInstance().getLocationAndCode();
    for(const auto& loc : ChimeraTK::VariableMapper::getInstance().getAllLocations()) {
      int codeToSet = 10;
      bool defaultUsed = true;
      // if no code is set in xml file, 10 is default
      if(locMap.find(loc) != locMap.end()) {
        codeToSet = locMap.find(loc)->second;
        defaultUsed = false;
      }

      auto* eq = find_device(loc);
      if(eq == nullptr) {
        add_location(codeToSet, loc);
      }
      else if(eq->fct_code() != codeToSet && !defaultUsed) {
        throw ChimeraTK::logic_error("Location '" + loc + "' has already a fct_code '" +
            std::to_string(eq->fct_code()) + "' from config file, that does not match with '" +
            std::to_string(codeToSet) + "' from xml file");
      }
    }

    // bind the existing properties of the server location before the shared-PV update path is frozen and before
    // the uninitialised-variable write below
    auto& variableMapper = ChimeraTK::VariableMapper::getInstance();
    if(variableMapper.hasServerLocation() && !variableMapper.getServerLocationProperties().empty()) {
      // get_syslocation() is present in every DOOCS server start
      EqFct* serverLocation = get_syslocation();
      // the effective isWriteable of a server-location description is the access mode of the existing property
      for(const auto& description : variableMapper.getServerLocationProperties()) {
        auto* property = serverLocation->find_property(description->name);
        if(property != nullptr) {
          static_cast<ChimeraTK::PropertyAttributes&>(*description).isWriteable = property->get_access() != 0;
        }
      }
      // the multi-write check runs here, after the isWriteable of the server-location descriptions is set
      checkMultiWriteMappings(variableMapper.getAllProperties(), {});
      doocsAdapter._serverLocationBinding = std::make_unique<ServerLocationBinding>(
          *serverLocation, variableMapper.getServerLocationProperties(), *doocsAdapter.updater);
    }

    doocsAdapter.writeableVariablesWithMultiplePropertiesIsFinal = true;

    // check for variables not yet initialised - we must guarantee that all to-application variables are written exactly
    // once at server start.
    for(auto& pv : doocsAdapter.getControlSystemPVManager()->getAllProcessVariables()) {
      if(!pv->isWriteable()) {
        continue;
      }
      if(pv->getVersionNumber() == ChimeraTK::VersionNumber(nullptr)) {
        // The variable has not yet been written. Do it now, even if we just send a 0.
        pv->write();
      }
    }

    // start the application and the updater
    ChimeraTK::ApplicationBase::getInstance().run();
    doocsAdapter.updater->run();
    if(doocsAdapter._serverLocationBinding) {
      doocsAdapter._serverLocationBinding->start(variableMapper.getServerLocationPollPeriod());
    }
    ChimeraTK::DoocsAdapter::isInitialised = true;
  }

  /********************************************************************************************************************/

  void DoocsAdapter::eqCancel() {
    ChimeraTK::DoocsAdapter::isInitialised = false;
    // stop the polling thread and the updater thread first, so no callback can reach the binding when it is reset
    if(doocsAdapter._serverLocationBinding) {
      doocsAdapter._serverLocationBinding->stop();
    }
    doocsAdapter.updater->stop();
    doocsAdapter._serverLocationBinding.reset();
  }

  /********************************************************************************************************************/

} // namespace ChimeraTK
