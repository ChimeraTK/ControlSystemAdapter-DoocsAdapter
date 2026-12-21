// SPDX-FileCopyrightText: Deutsches Elektronen-Synchrotron DESY, MSK, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "ServerPropertyBinding.h"

#include "DoocsAdapter.h"
#include "DoocsImage.h"
#include "DoocsUpdater.h"
#include "PropertyBase.h"
#include "PropertyDescription.h"

#include <ChimeraTK/Exception.h>
#include <ChimeraTK/MappedImage.h>
#include <ChimeraTK/NDRegisterAccessor.h>
#include <ChimeraTK/OneDRegisterAccessor.h>
#include <ChimeraTK/ScalarRegisterAccessor.h>
#include <ChimeraTK/SupportedUserTypes.h>

#include <doocs/EqAdr.h>

#include <eq_fct.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <format>
#include <iostream>
#include <string_view>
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

  static ImgFormat imgFormatFromDoocsHeader(IMH const& header) {
    switch(header.image_format) {
      case TTF2_IMAGE_FORMAT_GRAY:
        if(header.bpp == 1) {
          return ImgFormat::Gray8;
        }
        if(header.bpp == 2) {
          return ImgFormat::Gray16;
        }
        return ImgFormat::Unset;
      case TTF2_IMAGE_FORMAT_RGB:
        return ImgFormat::RGB24;
      case TTF2_IMAGE_FORMAT_RGBA:
        return ImgFormat::RGBA32;
      default:
        return ImgFormat::Unset;
    }
  }

  /********************************************************************************************************************/

  /// Number of image rows that fit into the process variable buffer.
  static unsigned imageRowsForPv(OneDRegisterAccessor<uint8_t>& imageAccessor, IMH const& header, ImgFormat format) {
    const auto bytesPerLine = static_cast<size_t>(header.width) * static_cast<size_t>(header.bpp);
    auto rows = static_cast<unsigned>(header.height);
    if(MappedImage::lengthForShape(header.width, header.height, format) > imageAccessor.getNElements()) {
      rows = static_cast<unsigned>((imageAccessor.getNElements() - sizeof(ImgHeader)) / bytesPerLine);
    }
    return rows;
  }

  /********************************************************************************************************************/

  /// Write a DOOCS image into the process variable, using the same layout as MappedDoocsImgIn in the DOOCS backend:
  /// an ImgHeader followed by the row-major pixel data.
  static void writeDoocsImageToPv(
      OneDRegisterAccessor<uint8_t>& imageAccessor, IMH const& header, unsigned char const* body) {
    const ImgFormat format = imgFormatFromDoocsHeader(header);
    if(format == ImgFormat::Unset) {
      throw ChimeraTK::logic_error("The DOOCS image format is not supported.");
    }
    const auto rows = imageRowsForPv(imageAccessor, header, format);
    const auto bytesPerLine = static_cast<size_t>(header.width) * static_cast<size_t>(header.bpp);
    const auto dataSize = static_cast<size_t>(rows) * bytesPerLine;

    MappedImage image(imageAccessor, MappedImage::InitData::No);
    image.setShape(header.width, rows, format);
    ImgHeader* imageHeader = image.header();
    imageHeader->effBitsPerPixel = header.ebitpp;
    imageHeader->frame = header.frame;
    imageHeader->x_start = header.x_start;
    imageHeader->y_start = header.y_start;
    imageHeader->scale_x = header.scale_x;
    imageHeader->scale_y = header.scale_y;

    std::memcpy(image.imgBody(), body, dataSize);
    std::memset(image.imgBody() + dataSize, 0, imageAccessor.getNElements() - sizeof(ImgHeader) - dataSize);
  }

  /********************************************************************************************************************/

  /// Whether the image in the process variable equals the DOOCS image.
  static bool pvImageMatchesDoocsImage(
      OneDRegisterAccessor<uint8_t>& imageAccessor, IMH const& header, unsigned char const* body) {
    const ImgFormat format = imgFormatFromDoocsHeader(header);
    if(format == ImgFormat::Unset) {
      return false;
    }
    MappedImage image(imageAccessor, MappedImage::InitData::No);
    const ImgHeader* imageHeader = image.header();
    if(imageHeader->image_format != format || imageHeader->width != static_cast<uint32_t>(header.width) ||
        imageHeader->height != static_cast<uint32_t>(header.height)) {
      return false;
    }
    if(imageHeader->effBitsPerPixel != static_cast<uint32_t>(header.ebitpp) || imageHeader->frame != header.frame ||
        imageHeader->x_start != header.x_start || imageHeader->y_start != header.y_start ||
        imageHeader->scale_x != header.scale_x || imageHeader->scale_y != header.scale_y) {
      return false;
    }
    const auto rows = imageRowsForPv(imageAccessor, header, format);
    const auto bytesPerLine = static_cast<size_t>(header.width) * static_cast<size_t>(header.bpp);
    return std::memcmp(image.imgBody(), body, static_cast<size_t>(rows) * bytesPerLine) == 0;
  }

  /********************************************************************************************************************/

  ServerPropertyBinding::ServerPropertyBinding(EqFct& serverLocation, doocs::Property& property,
      std::shared_ptr<PropertyDescription> const& description, DoocsUpdater& updater)
  : _serverLocation(serverLocation), _property(property), _description(description), _updater(updater),
    _alive(std::make_shared<bool>(true)) {
    createChannels();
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
  void ServerPropertyBinding::addScalarChannel(boost::shared_ptr<NDRegisterAccessor<PvType>> const& accessor,
      std::function<PvType(doocs::EqData const&)> const& readPayload,
      std::function<void(doocs::EqData&, PvType const&)> const& writePayload) {
    PvChannel channel;
    channel.readable = accessor->isReadable();
    channel.pvMatchesPayload = [accessor, readPayload](doocs::EqData const& payload) {
      return accessor->accessData(0) == readPayload(payload);
    };
    channel.setPayloadFromPv = [accessor, writePayload](
                                   doocs::EqData& payload) { writePayload(payload, accessor->accessData(0)); };
    channel.setPvFromPayload = [accessor, readPayload](doocs::EqData const& payload, VersionNumber const& version) {
      if(!accessor->isWriteable()) {
        return;
      }
      accessor->accessData(0) = readPayload(payload);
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
  void ServerPropertyBinding::addArrayChannel(boost::shared_ptr<NDRegisterAccessor<PvType>> const& accessor,
      std::function<PvType(doocs::EqData const&, int)> const& readPayloadElement) {
    PvChannel channel;
    channel.readable = accessor->isReadable();
    channel.pvMatchesPayload = [accessor, readPayloadElement](doocs::EqData const& payload) {
      const auto& data = accessor->accessChannel(0);
      for(size_t i = 0; i < data.size(); ++i) {
        if(data[i] != readPayloadElement(payload, static_cast<int>(i))) {
          return false;
        }
      }
      return true;
    };
    channel.setPayloadFromPv = [accessor](doocs::EqData& payload) {
      const auto& data = accessor->accessChannel(0);
      payload.set(data.begin(), data.end());
    };
    channel.setPvFromPayload = [accessor, readPayloadElement](
                                   doocs::EqData const& payload, VersionNumber const& version) {
      if(!accessor->isWriteable()) {
        return;
      }
      auto& data = accessor->accessChannel(0);
      for(size_t i = 0; i < data.size(); ++i) {
        data[i] = readPayloadElement(payload, static_cast<int>(i));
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
    size_t nSamples = 0;
    callForType(untypedPv->getValueType(), [&](auto const& t) {
      using T = std::decay_t<decltype(t)>;
      nSamples = dynamic_cast<NDRegisterAccessor<T>&>(*untypedPv).getNumberOfSamples();
    });

    int expectedDataType;
    try {
      expectedDataType = expectedDoocsDataType(*_description, untypedPv->getValueType(), nSamples);
    }
    catch(ChimeraTK::logic_error const& error) {
      throwVerificationError(error.what());
    }
    if(expectedDataType != _property.data_type()) {
      throwVerificationError(std::format("the mapping describes DOOCS data type {} but the property has data type {}",
          doocs::EqData::type_string(expectedDataType), _property.data_type_string()));
    }

    /// Compare the sample count of the process variable with the length of the existing array or spectrum.
    auto checkLength = [&](size_t existingLength) {
      if(existingLength != nSamples) {
        throwVerificationError(std::format(
            "the process variable has {} samples but the property has length {}", nSamples, existingLength));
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
          addScalarChannel<int32_t>(
              _updater.getMappedProcessVariable<int32_t>(source),
              [](doocs::EqData const& payload) { return payload.get_int(); },
              [](doocs::EqData& payload, int32_t const& value) { payload.set(value); });
          break;
        case DATA_FLOAT:
          addScalarChannel<float>(
              _updater.getMappedProcessVariable<float>(source),
              [](doocs::EqData const& payload) { return payload.get_float(); },
              [](doocs::EqData& payload, float const& value) { payload.set(value); });
          break;
        case DATA_DOUBLE:
          addScalarChannel<double>(
              _updater.getMappedProcessVariable<double>(source),
              [](doocs::EqData const& payload) { return payload.get_double(); },
              [](doocs::EqData& payload, double const& value) { payload.set(value); });
          break;
        case DATA_BOOL:
          addScalarChannel<ChimeraTK::Boolean>(
              _updater.getMappedProcessVariable<ChimeraTK::Boolean>(source),
              [](doocs::EqData const& payload) { return ChimeraTK::Boolean(payload.get_bool()); },
              [](doocs::EqData& payload, ChimeraTK::Boolean const& value) { payload.set(static_cast<bool>(value)); });
          break;
        case DATA_TEXT:
          addScalarChannel<std::string>(
              _updater.getMappedProcessVariable<std::string>(source),
              [](doocs::EqData const& payload) { return payload.get_string(); },
              [](doocs::EqData& payload, std::string const& value) { payload.set(std::string_view(value)); });
          break;
        case DATA_A_BYTE: {
          checkLength(static_cast<size_t>(requirePayload().length()));
          addArrayChannel<uint8_t>(_updater.getMappedProcessVariable<uint8_t>(source),
              [](doocs::EqData const& payload, int i) { return static_cast<uint8_t>(payload.get_char_array()[i]); });
          break;
        }
        case DATA_A_SHORT:
          checkLength(static_cast<size_t>(requirePayload().length()));
          addArrayChannel<int16_t>(_updater.getMappedProcessVariable<int16_t>(source),
              [](doocs::EqData const& payload, int i) { return payload.get_short(i); });
          break;
        case DATA_A_INT:
          checkLength(static_cast<size_t>(requirePayload().length()));
          addArrayChannel<int32_t>(_updater.getMappedProcessVariable<int32_t>(source),
              [](doocs::EqData const& payload, int i) { return payload.get_int(i); });
          break;
        case DATA_A_LONG:
          checkLength(static_cast<size_t>(requirePayload().length()));
          addArrayChannel<int64_t>(_updater.getMappedProcessVariable<int64_t>(source),
              [](doocs::EqData const& payload, int i) { return payload.get_long(i); });
          break;
        case DATA_A_FLOAT:
          checkLength(static_cast<size_t>(requirePayload().length()));
          addArrayChannel<float>(_updater.getMappedProcessVariable<float>(source),
              [](doocs::EqData const& payload, int i) { return payload.get_float(i); });
          break;
        case DATA_A_DOUBLE:
          checkLength(static_cast<size_t>(requirePayload().length()));
          addArrayChannel<double>(_updater.getMappedProcessVariable<double>(source),
              [](doocs::EqData const& payload, int i) { return payload.get_double(i); });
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
      checkLength(spectrum->d_spect_array.d_spect_array_len);

      auto accessor = _updater.getMappedProcessVariable<float>(spectrumDescription.source);
      PvChannel channel;
      channel.readable = accessor->isReadable();
      channel.pvMatchesPayload = [accessor](doocs::EqData const& currentPayload) {
        const SPECTRUM* currentSpectrum = currentPayload.get_spectrum();
        if(currentSpectrum == nullptr) {
          return false;
        }
        const auto& data = accessor->accessChannel(0);
        if(data.size() != currentSpectrum->d_spect_array.d_spect_array_len) {
          return false;
        }
        for(size_t i = 0; i < data.size(); ++i) {
          if(data[i] != currentSpectrum->d_spect_array.d_spect_array_val[i]) {
            return false;
          }
        }
        return true;
      };
      channel.setPayloadFromPv = [accessor](doocs::EqData& payloadToSet) {
        const SPECTRUM* currentSpectrum = payloadToSet.get_spectrum();
        if(currentSpectrum == nullptr) {
          return;
        }
        // Keep the spectrum metadata of the property and replace only the payload samples.
        std::string comment;
        if(currentSpectrum->comment.comment_val != nullptr) {
          comment.assign(currentSpectrum->comment.comment_val, currentSpectrum->comment.comment_len);
        }
        auto& data = accessor->accessChannel(0);
        SPECTRUM updatedSpectrum = *currentSpectrum;
        updatedSpectrum.comment.comment_val = comment.empty() ? nullptr : comment.data();
        updatedSpectrum.d_spect_array.d_spect_array_len = static_cast<unsigned int>(data.size());
        updatedSpectrum.d_spect_array.d_spect_array_val = data.data();
        payloadToSet.set(updatedSpectrum);
      };
      channel.setPvFromPayload = [accessor](doocs::EqData const& payloadToRead, VersionNumber const& version) {
        if(!accessor->isWriteable()) {
          return;
        }
        const SPECTRUM* currentSpectrum = payloadToRead.get_spectrum();
        if(currentSpectrum == nullptr) {
          return;
        }
        auto& data = accessor->accessChannel(0);
        const size_t count = std::min<size_t>(data.size(), currentSpectrum->d_spect_array.d_spect_array_len);
        for(size_t i = 0; i < count; ++i) {
          data[i] = currentSpectrum->d_spect_array.d_spect_array_val[i];
        }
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
      channel.pvMatchesPayload = [accessor](doocs::EqData const& payload) {
        unsigned char* body = nullptr;
        int bodyLength = 0;
        IMH header{};
        if(payload.get_image(&body, &bodyLength, &header) == 0 || body == nullptr) {
          return false;
        }
        OneDRegisterAccessor<uint8_t> imageAccessor(accessor);
        return pvImageMatchesDoocsImage(imageAccessor, header, body);
      };
      channel.setPayloadFromPv = [accessor](doocs::EqData& payload) {
        OneDRegisterAccessor<uint8_t> imageAccessor(accessor);
        MappedDoocsImg image(imageAccessor, MappedDoocsImg::InitData::No);
        IMH header{};
        unsigned char* body = image.asDoocsImg(&header);
        if(body == nullptr) {
          return;
        }
        payload.set_image(body, header.length, &header);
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
        writeDoocsImageToPv(imageAccessor, header, body);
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
      checkLength(static_cast<size_t>(requirePayload().length()));
      auto xAccessor = _updater.getMappedProcessVariable<float>(xyDescription.xSource);
      auto yAccessor = _updater.getMappedProcessVariable<float>(xyDescription.ySource);
      PvChannel channel;
      channel.readable = xAccessor->isReadable() || yAccessor->isReadable();
      channel.pvMatchesPayload = [xAccessor, yAccessor](doocs::EqData const& payload) {
        const auto& xData = xAccessor->accessChannel(0);
        const auto& yData = yAccessor->accessChannel(0);
        const int length = payload.length();
        if(xData.size() != static_cast<size_t>(length) || yData.size() != static_cast<size_t>(length)) {
          return false;
        }
        for(int i = 0; i < length; ++i) {
          const XY* xy = payload.get_xy(i);
          if(xy == nullptr || xy->x_data != xData[i] || xy->y_data != yData[i]) {
            return false;
          }
        }
        return true;
      };
      channel.setPayloadFromPv = [xAccessor, yAccessor](doocs::EqData& payload) {
        const auto& xData = xAccessor->accessChannel(0);
        const auto& yData = yAccessor->accessChannel(0);
        const int length = payload.length();
        const size_t count = std::min<size_t>(static_cast<size_t>(length), std::min(xData.size(), yData.size()));
        for(size_t i = 0; i < count; ++i) {
          payload.set(XY{xData[i], yData[i]}, static_cast<int>(i));
        }
      };
      channel.setPvFromPayload = [xAccessor, yAccessor](doocs::EqData const& payload, VersionNumber const& version) {
        const bool xWriteable = xAccessor->isWriteable();
        const bool yWriteable = yAccessor->isWriteable();
        if(!xWriteable && !yWriteable) {
          return;
        }
        auto& xData = xAccessor->accessChannel(0);
        auto& yData = yAccessor->accessChannel(0);
        const int length = payload.length();
        for(int i = 0; i < length; ++i) {
          const XY* xy = payload.get_xy(i);
          if(xy == nullptr) {
            break;
          }
          if(static_cast<size_t>(i) < xData.size()) {
            xData[i] = xy->x_data;
          }
          if(static_cast<size_t>(i) < yData.size()) {
            yData[i] = xy->y_data;
          }
        }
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
      auto i1Accessor = _updater.getMappedProcessVariable<int>(ifffDescription.i1Source);
      auto f1Accessor = _updater.getMappedProcessVariable<float>(ifffDescription.f1Source);
      auto f2Accessor = _updater.getMappedProcessVariable<float>(ifffDescription.f2Source);
      auto f3Accessor = _updater.getMappedProcessVariable<float>(ifffDescription.f3Source);
      PvChannel channel;
      channel.readable =
          i1Accessor->isReadable() || f1Accessor->isReadable() || f2Accessor->isReadable() || f3Accessor->isReadable();
      channel.pvMatchesPayload = [i1Accessor, f1Accessor, f2Accessor, f3Accessor](doocs::EqData const& payload) {
        const IFFF* ifff = payload.get_ifff();
        if(ifff == nullptr) {
          return false;
        }
        return i1Accessor->accessData(0) == ifff->i1_data && f1Accessor->accessData(0) == ifff->f1_data &&
            f2Accessor->accessData(0) == ifff->f2_data && f3Accessor->accessData(0) == ifff->f3_data;
      };
      channel.setPayloadFromPv = [i1Accessor, f1Accessor, f2Accessor, f3Accessor](doocs::EqData& payload) {
        payload.set(
            i1Accessor->accessData(0), f1Accessor->accessData(0), f2Accessor->accessData(0), f3Accessor->accessData(0));
      };
      channel.setPvFromPayload = [i1Accessor, f1Accessor, f2Accessor, f3Accessor](
                                     doocs::EqData const& payload, VersionNumber const& version) {
        const IFFF* ifff = payload.get_ifff();
        if(ifff == nullptr) {
          return;
        }
        if(i1Accessor->isWriteable()) {
          i1Accessor->accessData(0) = ifff->i1_data;
          i1Accessor->write(version);
        }
        if(f1Accessor->isWriteable()) {
          f1Accessor->accessData(0) = ifff->f1_data;
          f1Accessor->write(version);
        }
        if(f2Accessor->isWriteable()) {
          f2Accessor->accessData(0) = ifff->f2_data;
          f2Accessor->write(version);
        }
        if(f3Accessor->isWriteable()) {
          f3Accessor->accessData(0) = ifff->f3_data;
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
      channel.pvMatchesPayload = [accessor](doocs::EqData const& payload) {
        const IIII* iiii = payload.get_iiii();
        if(iiii == nullptr) {
          return false;
        }
        return accessor->accessData(0) == iiii->i1_data && accessor->accessData(1) == iiii->i2_data &&
            accessor->accessData(2) == iiii->i3_data && accessor->accessData(3) == iiii->i4_data;
      };
      channel.setPayloadFromPv = [accessor](doocs::EqData& payload) {
        payload.set(accessor->accessData(0), accessor->accessData(1), accessor->accessData(2), accessor->accessData(3));
      };
      channel.setPvFromPayload = [accessor](doocs::EqData const& payload, VersionNumber const& version) {
        if(!accessor->isWriteable()) {
          return;
        }
        const IIII* iiii = payload.get_iiii();
        if(iiii == nullptr) {
          return;
        }
        accessor->accessData(0) = iiii->i1_data;
        accessor->accessData(1) = iiii->i2_data;
        accessor->accessData(2) = iiii->i3_data;
        accessor->accessData(3) = iiii->i4_data;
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
      channel.addUpdaterCallback(_updater, &_serverLocation, [this] { updateProperty(); });
    }
  }

  /********************************************************************************************************************/

  void ServerPropertyBinding::registerSharedPvCallbacks() {
    auto& sharedPVMap = doocsAdapter.writeableVariablesWithMultipleProperties;
    // A shared process variable written by another property has to update this property, like a created property.
    // A read-only existing property is never written from a process variable: updateProperty() checks the access
    // mode under the server-location lock, so a property made read-only at run time (is_writeable_source) is
    // skipped too.
    for(const auto& pvName : _description->getReadSources()) {
      if(sharedPVMap.find(pvName) == sharedPVMap.end()) {
        continue;
      }
      auto aliveToken = _alive;
      sharedPVMap[pvName].emplace_back([this, aliveToken](bool handleLocking, const boost::shared_ptr<PropertyBase>&) {
        if(!*aliveToken) {
          return;
        }
        if(handleLocking) {
          _serverLocation.lock();
        }
        updateProperty();
        if(handleLocking) {
          _serverLocation.unlock();
        }
      });
    }
    // When this binding writes the process variables, other properties using them have to be updated.
    for(const auto& pvName : _description->getWriteSources()) {
      if(sharedPVMap.find(pvName) == sharedPVMap.end()) {
        continue;
      }
      _sharedPVSubscriptions.insert(pvName);
    }
  }

  /********************************************************************************************************************/

  void ServerPropertyBinding::notifySharedPvs() const {
    for(const auto& pvName : _sharedPVSubscriptions) {
      auto const& listeners = doocsAdapter.writeableVariablesWithMultipleProperties.at(pvName);
      for(const auto& listener : listeners) {
        // The binding is not a PropertyBase, so it cannot pass itself as the caller.
        listener(true, {});
      }
    }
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

  void ServerPropertyBinding::setPvFromPayload(doocs::EqData const& payload, VersionNumber const& version) {
    for(auto& channel : _channels) {
      channel.setPvFromPayload(payload, version);
    }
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
    setPvFromPayload(*payload, VersionNumber(std::chrono::system_clock::now()));
    recordLastKnown(*payload);
    lock.unlock();
    notifySharedPvs();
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
    setPvFromPayload(*payload, VersionNumber(std::chrono::system_clock::now()));
    recordLastKnown(*payload);
    lock.unlock();
    notifySharedPvs();
  }

  /********************************************************************************************************************/

} // namespace ChimeraTK
