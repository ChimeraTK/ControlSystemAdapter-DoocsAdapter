// SPDX-FileCopyrightText: Deutsches Elektronen-Synchrotron DESY, MSK, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later
#pragma once

#include "PropertyBase.h"
#include "PropertyDescription.h"

#include <ChimeraTK/ControlSystemAdapter/ControlSystemPVManager.h>
#include <ChimeraTK/DataConsistencyGroup.h>
#include <ChimeraTK/OneDRegisterAccessor.h>
#include <ChimeraTK/ScalarRegisterAccessor.h>

#include <doocs/Server.h>

#include <eq_fct.h>

#include <memory>

namespace ChimeraTK {

  class ServerLocationBinding;

  /** The main adapter class. With this tool the EqFct should shrink to about 4
   * lines of code (plus boiler plate).
   */
  class DoocsAdapter {
   public:
    DoocsAdapter();
    ~DoocsAdapter();
    /// Check that no process variable is mapped to more than one writable property and throw a
    /// ChimeraTK::logic_error on the first violation. The skipped properties are left out of the check.
    static void checkMultiWriteMappings(std::list<std::shared_ptr<PropertyDescription>> const& properties,
        std::set<std::shared_ptr<PropertyDescription>> const& skippedProperties);

    [[nodiscard]] boost::shared_ptr<DevicePVManager> const& getDevicePVManager() const;
    [[nodiscard]] boost::shared_ptr<ControlSystemPVManager> const& getControlSystemPVManager() const;

    boost::shared_ptr<DoocsUpdater> updater;

    // An atomic bool which is set true in post_init_epilog to indicate that doocs
    // is ready. Only used in testing.
    static std::atomic<bool> isInitialised;

    // A convenience function to wait until the adapter is initialised.
    static void waitUntilInitialised();

    // Function used by the property implementations to decide whether to print a "data loss" warning
    static bool checkPrintDataLossWarning(size_t counter);

    /// prepare list of properties connected to the same PV
    void findReverseMapping();

    // Maps PV names to lists of callbacks to invoke when the PV changes. Entries are created for:
    //  - writable PVs mapped to multiple properties (to synchronise their DOOCS buffers)
    //  - PVs referenced as isWriteableSource (to switch properties between read-only and read-write)
    // Callbacks are registered by subscribeToSharedPV() and setIsWriteableSource().
    std::map<std::string, PVChangeListeners> writeableVariablesWithMultipleProperties;
    // helper for optimization in evaluation of above map
    // we will not care about locking of writeableVariablesWithMultipleProperties, since only changed during server
    // setup; last modification from postInitEpilog.
    std::atomic<bool> writeableVariablesWithMultiplePropertiesIsFinal = false;

    // create the doocs::Server object
    static std::unique_ptr<doocs::Server> createServer();

    boost::shared_ptr<ControlSystemPVManager> getControlSystemPVManager() { return _controlSystemPVManager; }

    static void eqInitProlog();
    static void postInitEpilog();
    static void eqCancel();

   protected:
    boost::shared_ptr<DevicePVManager> _devicePVManager;
    boost::shared_ptr<ControlSystemPVManager> _controlSystemPVManager;
    std::unique_ptr<ServerLocationBinding> _serverLocationBinding;
  };

} // namespace ChimeraTK

extern ChimeraTK::DoocsAdapter doocsAdapter;
