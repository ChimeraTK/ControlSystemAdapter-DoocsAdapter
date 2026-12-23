// SPDX-FileCopyrightText: Deutsches Elektronen-Synchrotron DESY, MSK, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "DoocsPayload.h"

#include "DoocsImage.h"

#include <ChimeraTK/Boolean.h>
#include <ChimeraTK/MappedImage.h>

#include <algorithm>
#include <cstring>
#include <string>
#include <string_view>

namespace ChimeraTK {

  /********************************************************************************************************************/

  template<>
  int32_t DoocsScalarPayload<int32_t>::read(doocs::EqData const& payload) {
    return payload.get_int();
  }

  /********************************************************************************************************************/

  template<>
  void DoocsScalarPayload<int32_t>::write(doocs::EqData& payload, int32_t const& value) {
    payload.set(value);
  }

  /********************************************************************************************************************/

  template<>
  float DoocsScalarPayload<float>::read(doocs::EqData const& payload) {
    return payload.get_float();
  }

  /********************************************************************************************************************/

  template<>
  void DoocsScalarPayload<float>::write(doocs::EqData& payload, float const& value) {
    payload.set(value);
  }

  /********************************************************************************************************************/

  template<>
  double DoocsScalarPayload<double>::read(doocs::EqData const& payload) {
    return payload.get_double();
  }

  /********************************************************************************************************************/

  template<>
  void DoocsScalarPayload<double>::write(doocs::EqData& payload, double const& value) {
    payload.set(value);
  }

  /********************************************************************************************************************/

  template<>
  ChimeraTK::Boolean DoocsScalarPayload<ChimeraTK::Boolean>::read(doocs::EqData const& payload) {
    return {payload.get_bool()};
  }

  /********************************************************************************************************************/

  template<>
  void DoocsScalarPayload<ChimeraTK::Boolean>::write(doocs::EqData& payload, ChimeraTK::Boolean const& value) {
    payload.set(static_cast<bool>(value));
  }

  /********************************************************************************************************************/

  template<>
  std::string DoocsScalarPayload<std::string>::read(doocs::EqData const& payload) {
    return payload.get_string();
  }

  /********************************************************************************************************************/

  template<>
  void DoocsScalarPayload<std::string>::write(doocs::EqData& payload, std::string const& value) {
    payload.set(std::string_view(value));
  }

  /********************************************************************************************************************/

  template<>
  uint8_t DoocsArrayPayload<uint8_t>::read(doocs::EqData const& payload, int index) {
    return static_cast<uint8_t>(payload.get_char_array()[index]);
  }

  /********************************************************************************************************************/

  template<>
  void DoocsArrayPayload<uint8_t>::write(
      doocs::EqData& payload, boost::shared_ptr<NDRegisterAccessor<uint8_t>> const& accessor) {
    const auto& data = accessor->accessChannel(0);
    payload.set(data.begin(), data.end());
  }

  /********************************************************************************************************************/

  template<>
  int16_t DoocsArrayPayload<int16_t>::read(doocs::EqData const& payload, int index) {
    return payload.get_short(index);
  }

  /********************************************************************************************************************/

  template<>
  void DoocsArrayPayload<int16_t>::write(
      doocs::EqData& payload, boost::shared_ptr<NDRegisterAccessor<int16_t>> const& accessor) {
    const auto& data = accessor->accessChannel(0);
    payload.set(data.begin(), data.end());
  }

  /********************************************************************************************************************/

  template<>
  int32_t DoocsArrayPayload<int32_t>::read(doocs::EqData const& payload, int index) {
    return payload.get_int(index);
  }

  /********************************************************************************************************************/

  template<>
  void DoocsArrayPayload<int32_t>::write(
      doocs::EqData& payload, boost::shared_ptr<NDRegisterAccessor<int32_t>> const& accessor) {
    const auto& data = accessor->accessChannel(0);
    payload.set(data.begin(), data.end());
  }

  /********************************************************************************************************************/

  template<>
  int64_t DoocsArrayPayload<int64_t>::read(doocs::EqData const& payload, int index) {
    return payload.get_long(index);
  }

  /********************************************************************************************************************/

  template<>
  void DoocsArrayPayload<int64_t>::write(
      doocs::EqData& payload, boost::shared_ptr<NDRegisterAccessor<int64_t>> const& accessor) {
    const auto& data = accessor->accessChannel(0);
    payload.set(data.begin(), data.end());
  }

  /********************************************************************************************************************/

  template<>
  float DoocsArrayPayload<float>::read(doocs::EqData const& payload, int index) {
    return payload.get_float(index);
  }

  /********************************************************************************************************************/

  template<>
  void DoocsArrayPayload<float>::write(
      doocs::EqData& payload, boost::shared_ptr<NDRegisterAccessor<float>> const& accessor) {
    const auto& data = accessor->accessChannel(0);
    payload.set(data.begin(), data.end());
  }

  /********************************************************************************************************************/

  template<>
  double DoocsArrayPayload<double>::read(doocs::EqData const& payload, int index) {
    return payload.get_double(index);
  }

  /********************************************************************************************************************/

  template<>
  void DoocsArrayPayload<double>::write(
      doocs::EqData& payload, boost::shared_ptr<NDRegisterAccessor<double>> const& accessor) {
    const auto& data = accessor->accessChannel(0);
    payload.set(data.begin(), data.end());
  }

  /********************************************************************************************************************/

  bool DoocsSpectrumPayload::matches(
      doocs::EqData const& payload, boost::shared_ptr<NDRegisterAccessor<float>> const& accessor) {
    const SPECTRUM* spectrum = payload.get_spectrum();
    if(spectrum == nullptr) {
      return false;
    }
    const auto& data = accessor->accessChannel(0);
    if(data.size() != spectrum->d_spect_array.d_spect_array_len) {
      return false;
    }
    for(size_t i = 0; i < data.size(); ++i) {
      if(data[i] != spectrum->d_spect_array.d_spect_array_val[i]) {
        return false;
      }
    }
    return true;
  }

  /********************************************************************************************************************/

  void DoocsSpectrumPayload::writePayload(
      doocs::EqData& payload, boost::shared_ptr<NDRegisterAccessor<float>> const& accessor) {
    writePayload(payload, std::span<float>(accessor->accessChannel(0)));
  }

  /********************************************************************************************************************/

  void DoocsSpectrumPayload::writePv(
      SPECTRUM const& spectrum, boost::shared_ptr<NDRegisterAccessor<float>> const& accessor) {
    writePv(spectrum, accessor->accessChannel(0));
  }

  /********************************************************************************************************************/

  void DoocsSpectrumPayload::writePayload(doocs::EqData& payload, std::span<float> values) {
    const SPECTRUM* spectrum = payload.get_spectrum();
    if(spectrum == nullptr) {
      return;
    }
    // keep the spectrum metadata (comment, axis) of the payload and replace only the samples
    std::string comment;
    if(spectrum->comment.comment_val != nullptr) {
      comment.assign(spectrum->comment.comment_val, spectrum->comment.comment_len);
    }
    SPECTRUM updatedSpectrum = *spectrum;
    updatedSpectrum.comment.comment_val = comment.empty() ? nullptr : comment.data();
    updatedSpectrum.d_spect_array.d_spect_array_len = static_cast<unsigned int>(values.size());
    updatedSpectrum.d_spect_array.d_spect_array_val = values.data();
    payload.set(updatedSpectrum);
  }

  /********************************************************************************************************************/

  void DoocsSpectrumPayload::writeValues(SPECTRUM& spectrum, std::span<float const> values) {
    std::memcpy(spectrum.d_spect_array.d_spect_array_val, values.data(), values.size() * sizeof(float));
    spectrum.d_spect_array.d_spect_array_len = static_cast<unsigned int>(values.size());
  }

  /********************************************************************************************************************/

  void DoocsSpectrumPayload::writePv(SPECTRUM const& spectrum, std::span<float> values) {
    const size_t count = std::min<size_t>(values.size(), spectrum.d_spect_array.d_spect_array_len);
    for(size_t i = 0; i < count; ++i) {
      values[i] = spectrum.d_spect_array.d_spect_array_val[i];
    }
  }

  /********************************************************************************************************************/

  bool DoocsXyPayload::matches(doocs::EqData const& payload,
      boost::shared_ptr<NDRegisterAccessor<float>> const& xAccessor,
      boost::shared_ptr<NDRegisterAccessor<float>> const& yAccessor) {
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
  }

  /********************************************************************************************************************/

  void DoocsXyPayload::writePayload(doocs::EqData& payload,
      boost::shared_ptr<NDRegisterAccessor<float>> const& xAccessor,
      boost::shared_ptr<NDRegisterAccessor<float>> const& yAccessor) {
    const auto& xData = xAccessor->accessChannel(0);
    const auto& yData = yAccessor->accessChannel(0);
    const int length = payload.length();
    const size_t count = std::min<size_t>(static_cast<size_t>(length), std::min(xData.size(), yData.size()));
    for(size_t i = 0; i < count; ++i) {
      payload.set(XY{xData[i], yData[i]}, static_cast<int>(i));
    }
  }

  /********************************************************************************************************************/

  void DoocsXyPayload::writePv(int length, XY const* xy, boost::shared_ptr<NDRegisterAccessor<float>> const& xAccessor,
      boost::shared_ptr<NDRegisterAccessor<float>> const& yAccessor) {
    auto& xData = xAccessor->accessChannel(0);
    auto& yData = yAccessor->accessChannel(0);
    for(int i = 0; i < length; ++i) {
      if(xy == nullptr) {
        break;
      }
      if(static_cast<size_t>(i) < xData.size()) {
        xData[i] = xy[i].x_data;
      }
      if(static_cast<size_t>(i) < yData.size()) {
        yData[i] = xy[i].y_data;
      }
    }
  }

  /********************************************************************************************************************/

  void DoocsXyPayload::fill(
      D_xy& property, int length, std::span<float const> xValues, std::span<float const> yValues) {
    for(int i = 0; i < length; ++i) {
      property.fill_xy(i, xValues[static_cast<size_t>(i)], yValues[static_cast<size_t>(i)]);
    }
  }

  /********************************************************************************************************************/

  bool DoocsIfffPayload::matches(doocs::EqData const& payload, int i1, float f1, float f2, float f3) {
    const IFFF* ifff = payload.get_ifff();
    if(ifff == nullptr) {
      return false;
    }
    return ifff->i1_data == i1 && ifff->f1_data == f1 && ifff->f2_data == f2 && ifff->f3_data == f3;
  }

  /********************************************************************************************************************/

  void DoocsIfffPayload::writePayload(doocs::EqData& payload, int i1, float f1, float f2, float f3) {
    payload.set(i1, f1, f2, f3);
  }

  /********************************************************************************************************************/

  void DoocsIfffPayload::writePv(IFFF const& ifff, int& i1, float& f1, float& f2, float& f3) {
    i1 = ifff.i1_data;
    f1 = ifff.f1_data;
    f2 = ifff.f2_data;
    f3 = ifff.f3_data;
  }

  /********************************************************************************************************************/

  IFFF DoocsIfffPayload::make(int i1, float f1, float f2, float f3) {
    IFFF ifff{};
    ifff.i1_data = i1;
    ifff.f1_data = f1;
    ifff.f2_data = f2;
    ifff.f3_data = f3;
    return ifff;
  }

  /********************************************************************************************************************/

  bool DoocsIiiiPayload::matches(
      doocs::EqData const& payload, boost::shared_ptr<NDRegisterAccessor<int>> const& accessor) {
    const IIII* iiii = payload.get_iiii();
    if(iiii == nullptr) {
      return false;
    }
    return accessor->accessData(0) == iiii->i1_data && accessor->accessData(1) == iiii->i2_data &&
        accessor->accessData(2) == iiii->i3_data && accessor->accessData(3) == iiii->i4_data;
  }

  /********************************************************************************************************************/

  void DoocsIiiiPayload::writePayload(
      doocs::EqData& payload, boost::shared_ptr<NDRegisterAccessor<int>> const& accessor) {
    payload.set(accessor->accessData(0), accessor->accessData(1), accessor->accessData(2), accessor->accessData(3));
  }

  /********************************************************************************************************************/

  void DoocsIiiiPayload::writePv(IIII const& iiii, std::span<int> values) {
    if(values.size() < 4) {
      return;
    }
    values[0] = iiii.i1_data;
    values[1] = iiii.i2_data;
    values[2] = iiii.i3_data;
    values[3] = iiii.i4_data;
  }

  /********************************************************************************************************************/

  IIII DoocsIiiiPayload::make(std::span<int const> values) {
    IIII iiii{};
    if(values.size() < 4) {
      return iiii;
    }
    iiii.i1_data = values[0];
    iiii.i2_data = values[1];
    iiii.i3_data = values[2];
    iiii.i4_data = values[3];
    return iiii;
  }

  /********************************************************************************************************************/

  doocs::EqData DoocsIiiiPayload::payload(IIII const& iiii) {
    doocs::EqData data;
    data.set(iiii.i1_data, iiii.i2_data, iiii.i3_data, iiii.i4_data);
    return data;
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

  void DoocsImagePayload::writePv(
      OneDRegisterAccessor<uint8_t>& imageAccessor, IMH const& header, unsigned char const* body) {
    const ImgFormat format = imgFormatFromDoocsHeader(header);
    if(format == ImgFormat::Unset) {
      throw ChimeraTK::logic_error("The DOOCS image format is not supported.");
    }
    auto rows = imageRowsForPv(imageAccessor, header, format);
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

  void DoocsImagePayload::fromPv(OneDRegisterAccessor<uint8_t>& imageAccessor, IMH& header, doocs::EqData& payload) {
    MappedDoocsImg image(imageAccessor, MappedDoocsImg::InitData::No);
    unsigned char* body = image.asDoocsImg(&header);
    if(body == nullptr) {
      return;
    }
    payload.set_image(body, header.length, &header);
  }

  /********************************************************************************************************************/

  bool DoocsImagePayload::matches(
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

} // namespace ChimeraTK
