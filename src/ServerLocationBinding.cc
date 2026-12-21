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

namespace ChimeraTK {

  /********************************************************************************************************************/

  ServerLocationBinding::ServerLocationBinding(
      EqFct& serverLocation, std::list<std::shared_ptr<PropertyDescription>> const& descriptions, DoocsUpdater& updater)
  : _serverLocation(serverLocation) {
    for(const auto& description : descriptions) {
      doocs::Property* property = _serverLocation.find_property(description->name);
      if(property == nullptr) {
        throw ChimeraTK::logic_error(
            std::format("Server location '{}': property '{}' cannot be bound: the property does not exist",
                _serverLocation.name(), description->name));
      }
      _bindings.push_back(std::make_unique<ServerPropertyBinding>(_serverLocation, *property, description, updater));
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
          binding->poll();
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
