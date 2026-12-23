// SPDX-FileCopyrightText: Deutsches Elektronen-Synchrotron DESY, MSK, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later
#pragma once

#include <ChimeraTK/NDRegisterAccessor.h>
#include <ChimeraTK/VersionNumber.h>

#include <doocs/EqData.h>
#include <doocs/Property.h>

#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

class EqFct;

namespace ChimeraTK {

  class DoocsUpdater;
  struct PropertyDescription;

  /// Binds one existing property of the DOOCS server location to the process variable or variables of one
  /// PropertyDescription and synchronises them in both directions.
  class ServerPropertyBinding {
   public:
    /// The caller has resolved the property by name. Verifies the DOOCS data type and the sample count of the
    /// process variables against the existing property and throws ChimeraTK::logic_error on mismatch.
    ServerPropertyBinding(EqFct& serverLocation, doocs::Property& property,
        std::shared_ptr<PropertyDescription> const& description, DoocsUpdater& updater);
    ~ServerPropertyBinding();

    /// Copy the property value into the writable process variables with a new version number and record the last
    /// known value.
    void initialise();

    /// Register the updater and shared-PV callbacks with the process variable. Not called by the constructor, so
    /// ServerLocationBinding registers the callbacks of all bindings only after every binding was created and
    /// verified.
    void registerCallbacks();

    /// DoocsUpdater callback: send the process variable values to the property. The server-location lock must
    /// already be held.
    void updateProperty();

    /// Take the server-location lock, read the property and write a changed value to the writable process
    /// variables.
    void poll();

   private:
    /// Access to one process variable: transfers its value to and from the corresponding component of the DOOCS
    /// payload.
    struct PvChannel {
      std::function<bool(doocs::EqData const&)> pvMatchesPayload;
      std::function<void(doocs::EqData&)> setPayloadFromPv;
      std::function<void(doocs::EqData const&, VersionNumber const&)> setPvFromPayload;
      std::function<void(DoocsUpdater&, EqFct*, std::function<void()> const&)> addUpdaterCallback;
      bool readable{false};
      bool pvIsWriteable{false};
    };

    void createChannels();
    template<typename PvType>
    void addScalarChannel(boost::shared_ptr<NDRegisterAccessor<PvType>> const& accessor);
    template<typename PvType>
    void addArrayChannel(boost::shared_ptr<NDRegisterAccessor<PvType>> const& accessor);
    void registerUpdaterCallbacks();
    void registerSharedPvCallbacks();

    /// Read the property through the server location's get() handler. Returns an empty optional and logs an error
    /// if the result EqData carries an error.
    [[nodiscard]] std::optional<doocs::EqData> readPropertyPayload() const;
    /// Write the property through the server location's set() handler and return the result EqData.
    [[nodiscard]] doocs::EqData writePropertyPayload(doocs::EqData& payload) const;

    void recordLastKnown(doocs::EqData const& payload);
    [[nodiscard]] bool pvsMatchLastKnown() const;
    /// Write the payload to the writable process variables. Returns whether any process variable was written.
    [[nodiscard]] bool setPvFromPayload(doocs::EqData const& payload, VersionNumber const& version);
    void setPayloadFromPvs(doocs::EqData& payload) const;
    /// Invoke the shared-PV listeners of the process variables this binding has written. Must not be called with
    /// the server-location lock held.
    void notifySharedPvs() const;

    [[noreturn]] void throwVerificationError(std::string const& reason) const;

    EqFct& _serverLocation;
    doocs::Property& _property;
    std::shared_ptr<PropertyDescription> _description;
    DoocsUpdater& _updater;

    /// Channels hold accessors obtained from _updater, so they must be destroyed before it.
    std::vector<PvChannel> _channels;
    std::set<std::string> _sharedPVSubscriptions;

    doocs::EqData _lastKnown;
    bool _hasLastKnown{false};

    /// Version number poll() wrote to the process variables last, to bump it when the property timestamp repeats
    /// or goes backwards.
    VersionNumber _lastWrittenVersion;
    bool _hasLastWrittenVersion{false};

    /// The shared-PV callbacks outlive this object, so they check this token before touching it.
    std::shared_ptr<bool> _alive;
  };

} // namespace ChimeraTK
