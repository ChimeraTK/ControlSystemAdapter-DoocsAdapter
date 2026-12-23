// SPDX-FileCopyrightText: Deutsches Elektronen-Synchrotron DESY, MSK, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "SharedPVHelper.h"

#include "DoocsAdapter.h"

namespace ChimeraTK {

  /********************************************************************************************************************/

  void SharedPVHelper::addListener(std::string const& pvName, PVChangeListeners::value_type listener) {
    auto& sharedPVMap = doocsAdapter.writeableVariablesWithMultipleProperties;
    if(sharedPVMap.find(pvName) == sharedPVMap.end()) {
      return;
    }
    assert(!doocsAdapter.writeableVariablesWithMultiplePropertiesIsFinal);
    sharedPVMap[pvName].emplace_back(std::move(listener));
  }

  /********************************************************************************************************************/

  void SharedPVHelper::addSubscription(std::string const& pvName, std::set<std::string>& subscriptions) {
    if(doocsAdapter.writeableVariablesWithMultipleProperties.find(pvName) ==
        doocsAdapter.writeableVariablesWithMultipleProperties.end()) {
      return;
    }
    subscriptions.insert(pvName);
  }

  /********************************************************************************************************************/

  void SharedPVHelper::notifyListeners(
      std::string const& pvName, bool handleLocking, boost::shared_ptr<PropertyBase> const& caller) {
    auto const& listeners = doocsAdapter.writeableVariablesWithMultipleProperties.at(pvName);
    for(const auto& listener : listeners) {
      listener(handleLocking, caller);
    }
  }

  /********************************************************************************************************************/

  void SharedPVHelper::notifyAllListeners(
      std::set<std::string> const& subscribedPVs, bool handleLocking, boost::shared_ptr<PropertyBase> const& caller) {
    auto& sharedPVMap = doocsAdapter.writeableVariablesWithMultipleProperties;
    for(const auto& pvName : subscribedPVs) {
      if(sharedPVMap.find(pvName) == sharedPVMap.end()) {
        continue;
      }
      notifyListeners(pvName, handleLocking, caller);
    }
  }

  /********************************************************************************************************************/

} // namespace ChimeraTK
