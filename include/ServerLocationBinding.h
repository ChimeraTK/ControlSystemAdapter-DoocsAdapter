// SPDX-FileCopyrightText: Deutsches Elektronen-Synchrotron DESY, MSK, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later
#pragma once

#include <boost/core/noncopyable.hpp>
#include <boost/thread/thread.hpp> // NOLINT(misc-include-cleaner) boost::thread is declared in a detail header

#include <chrono>
#include <list>
#include <memory>

class EqFct;

namespace ChimeraTK {

  class DoocsUpdater;
  struct PropertyDescription;
  class ServerPropertyBinding;

  /// Owns all server-property bindings of the DOOCS server location `._SVR` and the polling thread.
  class ServerLocationBinding : boost::noncopyable {
   public:
    /// Resolves each description to the existing property on serverLocation under the description's name, creates a
    /// ServerPropertyBinding and calls initialise() on each. Throws ChimeraTK::logic_error naming the server
    /// location, the property and the reason if a property is missing or its data type mismatches.
    ServerLocationBinding(EqFct& serverLocation, std::list<std::shared_ptr<PropertyDescription>> const& descriptions,
        DoocsUpdater& updater);
    ~ServerLocationBinding() noexcept;

    /// Start the polling thread, which calls poll() on each binding once per period.
    void start(std::chrono::milliseconds period);
    /// Interrupt and join the polling thread. Must not be called with the server-location lock held.
    void stop();

   protected:
    EqFct& _serverLocation;
    std::list<std::unique_ptr<ServerPropertyBinding>> _bindings;
    boost::thread _pollThread;
  };

} // namespace ChimeraTK
