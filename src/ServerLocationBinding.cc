// SPDX-FileCopyrightText: Deutsches Elektronen-Synchrotron DESY, MSK, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ServerLocationBinding.h"

#include "DoocsUpdater.h"
#include "PropertyDescription.h"
#include "ServerPropertyBinding.h"

#include <ChimeraTK/cppext/threadName.hpp>
#include <ChimeraTK/Exception.h>

#include <doocs/Property.h>

#include <eq_fct.h>

#include <format>
#include <iostream>
#include <vector>

namespace ChimeraTK {

  /********************************************************************************************************************/

  ServerLocationBinding::ServerLocationBinding(
      EqFct& serverLocation, std::list<std::shared_ptr<PropertyDescription>> const& descriptions, DoocsUpdater& updater)
  : _serverLocation(serverLocation) {
    // Resolve every property before creating any binding: the ServerPropertyBinding constructor verifies the
    // description, so a failed construction must not have registered any callback or written any process variable.
    // The callbacks are registered and the process variables are written only once every binding is verified.
    std::vector<doocs::Property*> properties;
    std::vector<std::shared_ptr<PropertyDescription>> descriptionList;
    properties.reserve(descriptions.size());
    descriptionList.reserve(descriptions.size());
    for(const auto& description : descriptions) {
      doocs::Property* property = _serverLocation.find_property(description->name);
      if(property == nullptr) {
        throw ChimeraTK::logic_error(
            std::format("Server location '{}': property '{}' cannot be bound: the property does not exist",
                _serverLocation.name(), description->name));
      }
      properties.push_back(property);
      descriptionList.push_back(description);
    }
    for(size_t i = 0; i < properties.size(); ++i) {
      _bindings.push_back(
          std::make_unique<ServerPropertyBinding>(_serverLocation, *properties[i], descriptionList[i], updater));
    }
    for(auto& binding : _bindings) {
      binding->registerCallbacks();
    }
    for(auto& binding : _bindings) {
      binding->initialise();
    }
  }

  /********************************************************************************************************************/

  // stop() joins the polling thread, which can throw on failure to join; the destructor follows the same idiom as
  // DoocsUpdater::~DoocsUpdater()
  // NOLINTNEXTLINE(bugprone-exception-escape)
  ServerLocationBinding::~ServerLocationBinding() noexcept {
    stop();
  }

  /********************************************************************************************************************/

  void ServerLocationBinding::start(std::chrono::milliseconds period) {
    _pollThread = boost::thread([this, period] {
      cppext::setThreadName("ServerLocationBinding");
      while(true) {
        // the sleep is an interruption point, so stop() ends the thread here
        boost::this_thread::sleep_for(boost::chrono::milliseconds(period.count()));
        for(auto& binding : _bindings) {
          try {
            binding->poll();
          }
          catch(std::exception const& exception) {
            std::cerr << std::format("**** WARNING: Server location '{}': polling failed: {}", _serverLocation.name(),
                             exception.what())
                      << std::endl;
          }
        }
      }
    });
  }

  /********************************************************************************************************************/

  void ServerLocationBinding::stop() {
    if(!_pollThread.joinable()) {
      return;
    }
    _pollThread.interrupt();
    _pollThread.join();
  }

  /********************************************************************************************************************/

} // namespace ChimeraTK
