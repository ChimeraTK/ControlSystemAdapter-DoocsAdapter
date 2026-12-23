// SPDX-FileCopyrightText: Deutsches Elektronen-Synchrotron DESY, MSK, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ServerPropertyBinding.h"

#include "DoocsPayload.h"
#include "DoocsPVFactory.h"
#include "DoocsUpdater.h"
#include "PropertyBase.h"
#include "PropertyDescription.h"
#include "SharedPVHelper.h"

#include <ChimeraTK/Exception.h>
#include <ChimeraTK/NDRegisterAccessor.h>
#include <ChimeraTK/OneDRegisterAccessor.h>
#include <ChimeraTK/ScalarRegisterAccessor.h>
#include <ChimeraTK/SupportedUserTypes.h>

#include <doocs/EqAdr.h>

#include <eq_fct.h>

#include <algorithm>
#include <cstring>
#include <format>
#include <iostream>
#include <type_traits>
#include <utility>

namespace ChimeraTK {

  /********************************************************************************************************************/

  /// Source of the process variable the DOOCS data type of the description is derived from.
  static std::string primarySourceOf(PropertyDescription const& description) {
    if(auto const* autoDescription = dynamic_cast<AutoPropertyDescription const*>(&description)) {
      return autoDescription->source;
    }
    if(auto const* spectrumDescription = dynamic_cast<SpectrumDescription const*>(&description)) {
      return spectrumDescription->source;
    }
    if(auto const* imageDescription = dynamic_cast<ImageDescription const*>(&description)) {
      return imageDescription->source;
    }
    if(auto const* xyDescription = dynamic_cast<XyDescription const*>(&description)) {
      return xyDescription->xSource;
    }
    if(auto const* ifffDescription = dynamic_cast<IfffDescription const*>(&description)) {
      return ifffDescription->i1Source;
    }
    if(auto const* iiiiDescription = dynamic_cast<IiiiDescription const*>(&description)) {
      return iiiiDescription->iiiiSource;
    }
    throw ChimeraTK::logic_error("Unsupported property description type.");
  }

  /********************************************************************************************************************/

  /// Sample count of the process variable of the given source.
  static size_t samplesOfSource(DoocsUpdater& updater, std::string const& source) {
    auto untypedPv = updater.getMappedProcessVariableUnTyped(source);
    size_t nSamples = 0;
    callForType(untypedPv->getValueType(), [&](auto const& t) {
      using T = std::decay_t<decltype(t)>;
      nSamples = dynamic_cast<NDRegisterAccessor<T>&>(*untypedPv).getNumberOfSamples();
    });
    return nSamples;
  }

  /********************************************************************************************************************/

  ServerPropertyBinding::ServerPropertyBinding(EqFct& serverLocation, doocs::Property& property,
      std::shared_ptr<PropertyDescription> const& description, DoocsUpdater& updater)
  : _serverLocation(serverLocation), _property(property), _description(description), _updater(updater),
    _alive(std::make_shared<bool>(true)) {
    createChannels();
  }

  /********************************************************************************************************************/

  void ServerPropertyBinding::registerCallbacks() {
    registerUpdaterCallbacks();
    registerSharedPvCallbacks();
  }

  /********************************************************************************************************************/

  ServerPropertyBinding::~ServerPropertyBinding() {
    *_alive = false;
  }

  /********************************************************************************************************************/

  void ServerPropertyBinding::throwVerificationError(std::string const& reason) const {
    throw ChimeraTK::logic_error(std::format(
        "Server location '{}': property '{}' cannot be bound: {}", _serverLocation.name(), _description->name, reason));
  }

  /********************************************************************************************************************/

  template<typename PvType>
  void ServerPropertyBinding::addScalarChannel(boost::shared_ptr<NDRegisterAccessor<PvType>> const& accessor) {
    PvChannel channel;
    channel.readable = accessor->isReadable();
    channel.pvIsWriteable = accessor->isWriteable();
    channel.pvMatchesPayload = [accessor](doocs::EqData const& payload) {
      return accessor->accessData(0) == DoocsScalarPayload<PvType>::read(payload);
    };
    channel.setPayloadFromPv = [accessor](doocs::EqData& payload) {
      DoocsScalarPayload<PvType>::write(payload, accessor->accessData(0));
    };
    channel.setPvFromPayload = [accessor](doocs::EqData const& payload, VersionNumber const& version) {
      if(!accessor->isWriteable()) {
        return;
      }
      accessor->accessData(0) = DoocsScalarPayload<PvType>::read(payload);
      accessor->write(version);
    };
    channel.addUpdaterCallback = [accessor](
                                     DoocsUpdater& updater, EqFct* eqFct, std::function<void()> const& callback) {
      ScalarRegisterAccessor<PvType> scalarAccessor(accessor);
      updater.addVariable(scalarAccessor, eqFct, callback);
    };
    _channels.push_back(std::move(channel));
  }

  /********************************************************************************************************************/

  template<typename PvType>
  void ServerPropertyBinding::addArrayChannel(boost::shared_ptr<NDRegisterAccessor<PvType>> const& accessor) {
    PvChannel channel;
    channel.readable = accessor->isReadable();
    channel.pvIsWriteable = accessor->isWriteable();
    channel.pvMatchesPayload = [accessor](doocs::EqData const& payload) {
      const auto& data = accessor->accessChannel(0);
      for(size_t i = 0; i < data.size(); ++i) {
        if(data[i] != DoocsArrayPayload<PvType>::read(payload, static_cast<int>(i))) {
          return false;
        }
      }
      return true;
    };
    channel.setPayloadFromPv = [accessor](
                                   doocs::EqData& payload) { DoocsArrayPayload<PvType>::write(payload, accessor); };
    channel.setPvFromPayload = [accessor](doocs::EqData const& payload, VersionNumber const& version) {
      if(!accessor->isWriteable()) {
        return;
      }
      auto& data = accessor->accessChannel(0);
      for(size_t i = 0; i < data.size(); ++i) {
        data[i] = DoocsArrayPayload<PvType>::read(payload, static_cast<int>(i));
      }
      accessor->write(version);
    };
    channel.addUpdaterCallback = [accessor](
                                     DoocsUpdater& updater, EqFct* eqFct, std::function<void()> const& callback) {
      OneDRegisterAccessor<PvType> arrayAccessor(accessor);
      updater.addVariable(arrayAccessor, eqFct, callback);
    };
    _channels.push_back(std::move(channel));
  }

  /********************************************************************************************************************/

  void ServerPropertyBinding::createChannels() {
    PropertyDescription const& description = *_description;
    const std::type_info& requestedType = typeid(description);

    // The DOOCS data type the description maps to is derived from the already resolved process-variable type and
    // sample count. It has to match the data type of the existing property.
    TransferElement::SharedPtr untypedPv = _updater.getMappedProcessVariableUnTyped(primarySourceOf(*_description));
    size_t nSamples = samplesOfSource(_updater, primarySourceOf(*_description));

    int expectedDataType;
    try {
      expectedDataType = DoocsPVFactory::expectedDoocsDataType(*_description, untypedPv->getValueType(), nSamples);
    }
    catch(ChimeraTK::logic_error const& error) {
      throwVerificationError(error.what());
    }
    if(expectedDataType != _property.data_type()) {
      throwVerificationError(std::format("the mapping describes DOOCS data type {} but the property has data type {}",
          doocs::EqData::type_string(expectedDataType), _property.data_type_string()));
    }

    /// Compare the sample count of a process variable with the length of the property.
    auto checkLength = [this](size_t pvSamples, size_t propertyLength) {
      if(pvSamples != propertyLength) {
        throwVerificationError(std::format(
            "the process variable has {} samples but the property has length {}", pvSamples, propertyLength));
      }
    };

    /// Read the current property value; throws if it cannot be read.
    auto requirePayload = [this]() {
      auto payload = readPropertyPayload();
      if(!payload) {
        throwVerificationError("the current property value cannot be read");
      }
      return *payload;
    };

    if(requestedType == typeid(AutoPropertyDescription)) {
      const std::string source = dynamic_cast<AutoPropertyDescription const&>(*_description).source;
      switch(expectedDataType) {
        case DATA_INT:
          addScalarChannel<int32_t>(_updater.getMappedProcessVariable<int32_t>(source));
          break;
        case DATA_FLOAT:
          addScalarChannel<float>(_updater.getMappedProcessVariable<float>(source));
          break;
        case DATA_DOUBLE:
          addScalarChannel<double>(_updater.getMappedProcessVariable<double>(source));
          break;
        case DATA_BOOL:
          addScalarChannel<ChimeraTK::Boolean>(_updater.getMappedProcessVariable<ChimeraTK::Boolean>(source));
          break;
        case DATA_TEXT:
          addScalarChannel<std::string>(_updater.getMappedProcessVariable<std::string>(source));
          break;
        case DATA_A_BYTE:
          checkLength(nSamples, static_cast<size_t>(requirePayload().length()));
          addArrayChannel<uint8_t>(_updater.getMappedProcessVariable<uint8_t>(source));
          break;
        case DATA_A_SHORT:
          checkLength(nSamples, static_cast<size_t>(requirePayload().length()));
          addArrayChannel<int16_t>(_updater.getMappedProcessVariable<int16_t>(source));
          break;
        case DATA_A_INT:
          checkLength(nSamples, static_cast<size_t>(requirePayload().length()));
          addArrayChannel<int32_t>(_updater.getMappedProcessVariable<int32_t>(source));
          break;
        case DATA_A_LONG:
          checkLength(nSamples, static_cast<size_t>(requirePayload().length()));
          addArrayChannel<int64_t>(_updater.getMappedProcessVariable<int64_t>(source));
          break;
        case DATA_A_FLOAT:
          checkLength(nSamples, static_cast<size_t>(requirePayload().length()));
          addArrayChannel<float>(_updater.getMappedProcessVariable<float>(source));
          break;
        case DATA_A_DOUBLE:
          checkLength(nSamples, static_cast<size_t>(requirePayload().length()));
          addArrayChannel<double>(_updater.getMappedProcessVariable<double>(source));
          break;
        default:
          throwVerificationError(
              std::format("unsupported DOOCS data type {}", doocs::EqData::type_string(expectedDataType)));
      }
      return;
    }

    if(requestedType == typeid(SpectrumDescription)) {
      const auto& spectrumDescription = dynamic_cast<SpectrumDescription const&>(*_description);
      if(spectrumDescription.numberOfBuffers > 1) {
        throwVerificationError("buffered spectra are not supported");
      }
      const doocs::EqData payload = requirePayload();
      const SPECTRUM* spectrum = payload.get_spectrum();
      if(spectrum == nullptr) {
        throwVerificationError("the current property value is not a spectrum");
      }
      checkLength(nSamples, spectrum->d_spect_array.d_spect_array_len);

      auto accessor = _updater.getMappedProcessVariable<float>(spectrumDescription.source);
      PvChannel channel;
      channel.readable = accessor->isReadable();
      channel.pvIsWriteable = accessor->isWriteable();
      channel.pvMatchesPayload = [accessor](doocs::EqData const& currentPayload) {
        return DoocsSpectrumPayload::matches(currentPayload, accessor);
      };
      channel.setPayloadFromPv = [accessor](doocs::EqData& payloadToSet) {
        DoocsSpectrumPayload::writePayload(payloadToSet, accessor);
      };
      channel.setPvFromPayload = [accessor](doocs::EqData const& payloadToRead, VersionNumber const& version) {
        if(!accessor->isWriteable()) {
          return;
        }
        const SPECTRUM* currentSpectrum = payloadToRead.get_spectrum();
        if(currentSpectrum == nullptr) {
          return;
        }
        DoocsSpectrumPayload::writePv(*currentSpectrum, accessor);
        accessor->write(version);
      };
      channel.addUpdaterCallback = [accessor](
                                       DoocsUpdater& updater, EqFct* eqFct, std::function<void()> const& callback) {
        OneDRegisterAccessor<float> arrayAccessor(accessor);
        updater.addVariable(arrayAccessor, eqFct, callback);
      };
      _channels.push_back(std::move(channel));
      return;
    }

    if(requestedType == typeid(ImageDescription)) {
      const auto& imageDescription = dynamic_cast<ImageDescription const&>(*_description);
      auto accessor = _updater.getMappedProcessVariable<unsigned char>(imageDescription.source);
      PvChannel channel;
      channel.readable = accessor->isReadable();
      channel.pvIsWriteable = accessor->isWriteable();
      channel.pvMatchesPayload = [accessor](doocs::EqData const& payload) {
        unsigned char* body = nullptr;
        int bodyLength = 0;
        IMH header{};
        if(payload.get_image(&body, &bodyLength, &header) == 0 || body == nullptr) {
          return false;
        }
        OneDRegisterAccessor<uint8_t> imageAccessor(accessor);
        return DoocsImagePayload::matches(imageAccessor, header, body);
      };
      channel.setPayloadFromPv = [accessor](doocs::EqData& payload) {
        OneDRegisterAccessor<uint8_t> imageAccessor(accessor);
        IMH header{};
        DoocsImagePayload::fromPv(imageAccessor, header, payload);
      };
      channel.setPvFromPayload = [accessor](doocs::EqData const& payload, VersionNumber const& version) {
        if(!accessor->isWriteable()) {
          return;
        }
        unsigned char* body = nullptr;
        int bodyLength = 0;
        IMH header{};
        if(payload.get_image(&body, &bodyLength, &header) == 0 || body == nullptr) {
          return;
        }
        OneDRegisterAccessor<uint8_t> imageAccessor(accessor);
        DoocsImagePayload::writePv(imageAccessor, header, body);
        accessor->write(version);
      };
      channel.addUpdaterCallback = [accessor](
                                       DoocsUpdater& updater, EqFct* eqFct, std::function<void()> const& callback) {
        OneDRegisterAccessor<uint8_t> imageAccessor(accessor);
        updater.addVariable(imageAccessor, eqFct, callback);
      };
      _channels.push_back(std::move(channel));
      return;
    }

    if(requestedType == typeid(XyDescription)) {
      const auto& xyDescription = dynamic_cast<XyDescription const&>(*_description);
      const size_t propertyLength = static_cast<size_t>(requirePayload().length());
      for(const auto& source : {xyDescription.xSource, xyDescription.ySource}) {
        checkLength(samplesOfSource(_updater, source), propertyLength);
      }
      auto xAccessor = _updater.getMappedProcessVariable<float>(xyDescription.xSource);
      auto yAccessor = _updater.getMappedProcessVariable<float>(xyDescription.ySource);
      PvChannel channel;
      channel.readable = xAccessor->isReadable() || yAccessor->isReadable();
      channel.pvIsWriteable = xAccessor->isWriteable() || yAccessor->isWriteable();
      channel.pvMatchesPayload = [xAccessor, yAccessor](doocs::EqData const& payload) {
        return DoocsXyPayload::matches(payload, xAccessor, yAccessor);
      };
      channel.setPayloadFromPv = [xAccessor, yAccessor](doocs::EqData& payload) {
        DoocsXyPayload::writePayload(payload, xAccessor, yAccessor);
      };
      channel.setPvFromPayload = [xAccessor, yAccessor](doocs::EqData const& payload, VersionNumber const& version) {
        const bool xWriteable = xAccessor->isWriteable();
        const bool yWriteable = yAccessor->isWriteable();
        if(!xWriteable && !yWriteable) {
          return;
        }
        DoocsXyPayload::writePv(payload.length(), payload.get_xy(), xAccessor, yAccessor);
        if(xWriteable) {
          xAccessor->write(version);
        }
        if(yWriteable) {
          yAccessor->write(version);
        }
      };
      channel.addUpdaterCallback = [xAccessor, yAccessor](
                                       DoocsUpdater& updater, EqFct* eqFct, std::function<void()> const& callback) {
        if(xAccessor->isReadable()) {
          OneDRegisterAccessor<float> xArrayAccessor(xAccessor);
          updater.addVariable(xArrayAccessor, eqFct, callback);
        }
        if(yAccessor->isReadable()) {
          OneDRegisterAccessor<float> yArrayAccessor(yAccessor);
          updater.addVariable(yArrayAccessor, eqFct, callback);
        }
      };
      _channels.push_back(std::move(channel));
      return;
    }

    if(requestedType == typeid(IfffDescription)) {
      const auto& ifffDescription = dynamic_cast<IfffDescription const&>(*_description);
      for(const auto& source :
          {ifffDescription.i1Source, ifffDescription.f1Source, ifffDescription.f2Source, ifffDescription.f3Source}) {
        checkLength(samplesOfSource(_updater, source), 1);
      }
      auto i1Accessor = _updater.getMappedProcessVariable<int>(ifffDescription.i1Source);
      auto f1Accessor = _updater.getMappedProcessVariable<float>(ifffDescription.f1Source);
      auto f2Accessor = _updater.getMappedProcessVariable<float>(ifffDescription.f2Source);
      auto f3Accessor = _updater.getMappedProcessVariable<float>(ifffDescription.f3Source);
      PvChannel channel;
      channel.readable =
          i1Accessor->isReadable() || f1Accessor->isReadable() || f2Accessor->isReadable() || f3Accessor->isReadable();
      channel.pvIsWriteable = i1Accessor->isWriteable() || f1Accessor->isWriteable() || f2Accessor->isWriteable() ||
          f3Accessor->isWriteable();
      channel.pvMatchesPayload = [i1Accessor, f1Accessor, f2Accessor, f3Accessor](doocs::EqData const& payload) {
        return DoocsIfffPayload::matches(payload, i1Accessor->accessData(0), f1Accessor->accessData(0),
            f2Accessor->accessData(0), f3Accessor->accessData(0));
      };
      channel.setPayloadFromPv = [i1Accessor, f1Accessor, f2Accessor, f3Accessor](doocs::EqData& payload) {
        DoocsIfffPayload::writePayload(payload, i1Accessor->accessData(0), f1Accessor->accessData(0),
            f2Accessor->accessData(0), f3Accessor->accessData(0));
      };
      channel.setPvFromPayload = [i1Accessor, f1Accessor, f2Accessor, f3Accessor](
                                     doocs::EqData const& payload, VersionNumber const& version) {
        const IFFF* ifff = payload.get_ifff();
        if(ifff == nullptr) {
          return;
        }
        if(i1Accessor->isWriteable() || f1Accessor->isWriteable() || f2Accessor->isWriteable() ||
            f3Accessor->isWriteable()) {
          DoocsIfffPayload::writePv(*ifff, i1Accessor->accessData(0), f1Accessor->accessData(0),
              f2Accessor->accessData(0), f3Accessor->accessData(0));
        }
        if(i1Accessor->isWriteable()) {
          i1Accessor->write(version);
        }
        if(f1Accessor->isWriteable()) {
          f1Accessor->write(version);
        }
        if(f2Accessor->isWriteable()) {
          f2Accessor->write(version);
        }
        if(f3Accessor->isWriteable()) {
          f3Accessor->write(version);
        }
      };
      channel.addUpdaterCallback = [i1Accessor, f1Accessor, f2Accessor, f3Accessor](
                                       DoocsUpdater& updater, EqFct* eqFct, std::function<void()> const& callback) {
        if(i1Accessor->isReadable()) {
          ScalarRegisterAccessor<int> scalarAccessor(i1Accessor);
          updater.addVariable(scalarAccessor, eqFct, callback);
        }
        if(f1Accessor->isReadable()) {
          ScalarRegisterAccessor<float> scalarAccessor(f1Accessor);
          updater.addVariable(scalarAccessor, eqFct, callback);
        }
        if(f2Accessor->isReadable()) {
          ScalarRegisterAccessor<float> scalarAccessor(f2Accessor);
          updater.addVariable(scalarAccessor, eqFct, callback);
        }
        if(f3Accessor->isReadable()) {
          ScalarRegisterAccessor<float> scalarAccessor(f3Accessor);
          updater.addVariable(scalarAccessor, eqFct, callback);
        }
      };
      _channels.push_back(std::move(channel));
      return;
    }

    if(requestedType == typeid(IiiiDescription)) {
      const auto& iiiiDescription = dynamic_cast<IiiiDescription const&>(*_description);
      auto accessor = _updater.getMappedProcessVariable<int>(iiiiDescription.iiiiSource);
      if(nSamples != 4) {
        throwVerificationError(
            std::format("the process variable has {} samples but a D_iiii property needs exactly 4", nSamples));
      }
      PvChannel channel;
      channel.readable = accessor->isReadable();
      channel.pvIsWriteable = accessor->isWriteable();
      channel.pvMatchesPayload = [accessor](doocs::EqData const& payload) {
        return DoocsIiiiPayload::matches(payload, accessor);
      };
      channel.setPayloadFromPv = [accessor](
                                     doocs::EqData& payload) { DoocsIiiiPayload::writePayload(payload, accessor); };
      channel.setPvFromPayload = [accessor](doocs::EqData const& payload, VersionNumber const& version) {
        if(!accessor->isWriteable()) {
          return;
        }
        const IIII* iiii = payload.get_iiii();
        if(iiii == nullptr) {
          return;
        }
        DoocsIiiiPayload::writePv(*iiii, std::span<int>(accessor->accessChannel(0)));
        accessor->write(version);
      };
      channel.addUpdaterCallback = [accessor](
                                       DoocsUpdater& updater, EqFct* eqFct, std::function<void()> const& callback) {
        OneDRegisterAccessor<int> arrayAccessor(accessor);
        updater.addVariable(arrayAccessor, eqFct, callback);
      };
      _channels.push_back(std::move(channel));
      return;
    }

    throwVerificationError("unsupported property description type");
  }

  /********************************************************************************************************************/

  void ServerPropertyBinding::registerUpdaterCallbacks() {
    // Only a writable property is written from the process variables, so only then the changes of the process
    // variables are of interest.
    if(_property.get_access() == 0) {
      return;
    }
    for(auto& channel : _channels) {
      if(!channel.readable) {
        continue;
      }
      auto aliveToken = _alive;
      channel.addUpdaterCallback(_updater, &_serverLocation, [this, aliveToken] {
        if(!*aliveToken) {
          return;
        }
        updateProperty();
      });
    }
  }

  /********************************************************************************************************************/

  void ServerPropertyBinding::registerSharedPvCallbacks() {
    // A shared process variable written by another property has to update this property, like a created property.
    // A read-only existing property is never written from a process variable: updateProperty() checks the access
    // mode under the server-location lock, so a property made read-only at run time (is_writeable_source) is
    // skipped too.
    for(const auto& pvName : _description->getReadSources()) {
      auto aliveToken = _alive;
      SharedPVHelper::addListener(pvName, [this, aliveToken](bool, const boost::shared_ptr<PropertyBase>&) {
        if(!*aliveToken) {
          return;
        }
        // updateProperty() and recordLastKnown() require the server-location lock, whether or not the caller
        // asked for locking to be handled.
        auto lock = _serverLocation.get_lock();
        updateProperty();
      });
    }
    // When this binding writes the process variables, other properties using them have to be updated.
    for(const auto& pvName : _description->getWriteSources()) {
      SharedPVHelper::addSubscription(pvName, _sharedPVSubscriptions);
    }
  }

  /********************************************************************************************************************/

  void ServerPropertyBinding::notifySharedPvs() const {
    // The binding is not a PropertyBase, so it cannot pass itself as the caller.
    SharedPVHelper::notifyAllListeners(_sharedPVSubscriptions, true);
  }

  /********************************************************************************************************************/

  std::optional<doocs::EqData> ServerPropertyBinding::readPropertyPayload() const {
    EqAdr address;
    address.set_property(_description->name);
    doocs::EqData dataIn;
    doocs::EqData result;
    _serverLocation.get(&address, &dataIn, &result);
    if(result.error() != eq_errors::no_error) {
      std::cerr << std::format(
                       "**** WARNING: Server location '{}': reading property '{}' failed with DOOCS error {}. Skipping "
                       "the update.",
                       _serverLocation.name(), _description->name, static_cast<int>(result.error()))
                << std::endl;
      return std::nullopt;
    }
    return result;
  }

  /********************************************************************************************************************/

  doocs::EqData ServerPropertyBinding::writePropertyPayload(doocs::EqData& payload) const {
    EqAdr address;
    address.set_property(_description->name);
    doocs::EqData result;
    _serverLocation.set(&address, &payload, &result);
    return result;
  }

  /********************************************************************************************************************/

  void ServerPropertyBinding::recordLastKnown(doocs::EqData const& payload) {
    _lastKnown = payload;
    _hasLastKnown = true;
  }

  /********************************************************************************************************************/

  bool ServerPropertyBinding::pvsMatchLastKnown() const {
    if(!_hasLastKnown) {
      return false;
    }
    return std::ranges::all_of(
        _channels, [this](PvChannel const& channel) { return channel.pvMatchesPayload(_lastKnown); });
  }

  /********************************************************************************************************************/

  bool ServerPropertyBinding::setPvFromPayload(doocs::EqData const& payload, VersionNumber const& version) {
    // A process variable that is not writable is never written.
    bool wrotePv = false;
    for(auto& channel : _channels) {
      if(channel.pvIsWriteable) {
        channel.setPvFromPayload(payload, version);
        wrotePv = true;
      }
    }
    return wrotePv;
  }

  /********************************************************************************************************************/

  void ServerPropertyBinding::setPayloadFromPvs(doocs::EqData& payload) const {
    for(const auto& channel : _channels) {
      channel.setPayloadFromPv(payload);
    }
  }

  /********************************************************************************************************************/

  void ServerPropertyBinding::initialise() {
    auto lock = _serverLocation.get_lock();
    auto payload = readPropertyPayload();
    if(!payload) {
      return;
    }
    const bool wrotePv = setPvFromPayload(*payload, VersionNumber(payload->get_timestamp().to_time_point()));
    recordLastKnown(*payload);
    lock.unlock();
    if(wrotePv) {
      notifySharedPvs();
    }
  }

  /********************************************************************************************************************/

  void ServerPropertyBinding::updateProperty() {
    // The server-location lock is already held by the caller.
    // A read-only existing property is never written from a process variable.
    if(_property.get_access() == 0) {
      return;
    }
    if(pvsMatchLastKnown()) {
      return;
    }
    auto payload = readPropertyPayload();
    if(!payload) {
      return;
    }
    setPayloadFromPvs(*payload);
    doocs::EqData result = writePropertyPayload(*payload);
    if(result.error() != eq_errors::no_error) {
      std::cerr << std::format(
                       "**** WARNING: Server location '{}': writing property '{}' failed with DOOCS error {}. Skipping "
                       "the update.",
                       _serverLocation.name(), _description->name, static_cast<int>(result.error()))
                << std::endl;
      // the property may hold a different value, so read it back to keep the last known value correct
      auto actualPayload = readPropertyPayload();
      if(actualPayload) {
        recordLastKnown(*actualPayload);
      }
      return;
    }
    recordLastKnown(*payload);
  }

  /********************************************************************************************************************/

  void ServerPropertyBinding::poll() {
    auto lock = _serverLocation.get_lock();
    auto payload = readPropertyPayload();
    if(!payload) {
      return;
    }
    if(_hasLastKnown && payload->data_equal(_lastKnown)) {
      return;
    }
    VersionNumber version(payload->get_timestamp().to_time_point());
    if(_hasLastWrittenVersion && !(version > _lastWrittenVersion)) {
      version = VersionNumber();
    }
    _lastWrittenVersion = version;
    _hasLastWrittenVersion = true;
    bool wrotePv = setPvFromPayload(*payload, version);
    recordLastKnown(*payload);
    lock.unlock();
    if(wrotePv) {
      notifySharedPvs();
    }
  }

  /********************************************************************************************************************/

} // namespace ChimeraTK
