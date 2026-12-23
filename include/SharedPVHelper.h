// SPDX-FileCopyrightText: Deutsches Elektronen-Synchrotron DESY, MSK, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later
#pragma once

#include "PropertyBase.h"

#include <set>
#include <string>

namespace ChimeraTK {

  struct SharedPVHelper;

  /********************************************************************************************************************/

  /// Shared-PV registration and notification used by the created DOOCS properties (PropertyBase, registered by
  /// CSAdapterEqFct) and by the server-location binding.
  ///
  /// A process variable mapped to more than one writable property is a shared PV. The map
  /// DoocsAdapter::writeableVariablesWithMultipleProperties holds the listeners of such a PV, one per property that
  /// has to update its DOOCS buffer when another property writes the PV (subscribeToSharedPV) or that reacts on the
  /// value of a write-only is_writeable_source PV (setIsWriteableSource). A listener is invoked with a flag whether
  /// locking is needed and the property that triggered the change.
  ///
  /// These functions are the one place that knows how a listener is stored in the map and how the listeners of
  /// a PV are invoked. A property that writes a shared PV registers the PV in its subscribed set and notifies all
  /// listeners of the PV.
  struct SharedPVHelper {
    /// Register a listener for the PV, but only if the PV is a shared PV (has an entry in the map). The PV map is
    /// only modified during server setup, before writeableVariablesWithMultiplePropertiesIsFinal is set.
    static void addListener(std::string const& pvName, PVChangeListeners::value_type listener);

    /// Register the PV in the given subscription set when the PV is a shared PV, so the property's later writes
    /// notify its listeners, but excludes sources which the property writes to itself.
    static void addSubscription(std::string const& pvName, std::set<std::string>& subscriptions);

    /// Invoke the listeners of the given PV with the given caller (may be null when the writing side is not a
    /// PropertyBase, as the server-location binding is). The PV must be a shared PV.
    static void notifyListeners(
        std::string const& pvName, bool handleLocking, boost::shared_ptr<PropertyBase> const& caller = {});

    /// Invoke the listeners of all shared PVs in the subscription set, with the given caller. Entries of the set
    /// that are not in the map are skipped, so a subscription set may also hold non-shared PVs.
    static void notifyAllListeners(std::set<std::string> const& subscribedPVs, bool handleLocking,
        boost::shared_ptr<PropertyBase> const& caller = {});
  };

  /********************************************************************************************************************/

} // namespace ChimeraTK
