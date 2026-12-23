// SPDX-FileCopyrightText: Deutsches Elektronen-Synchrotron DESY, MSK, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later
#pragma once

#include <ChimeraTK/NDRegisterAccessor.h>
#include <ChimeraTK/OneDRegisterAccessor.h>

#include <doocs/EqData.h>

#include <D_xy.h>

#include <span>

namespace ChimeraTK {

  /// Shared payload conversion of the DOOCS property classes and the server-location binding: one helper per
  /// property kind transfers the payload of a DOOCS property to and from the values of its process variable
  /// accessors. Both sides use the same component layout here.
  ///
  /// The helpers only handle the payload and the accessor values; the caller writes the process variable with its
  /// own version number and its own consistency and metadata handling. The spectrum helper also owns the rule that
  /// the metadata of the existing spectrum is kept and only the samples are replaced; the image helper converts the
  /// DOOCS image header and body to and from the MappedImage layout of a one-dimensional unsigned char process
  /// variable.

  /********************************************************************************************************************/

  /// DOOCS scalar payload: the payload holds one scalar value.
  template<typename PvType>
  struct DoocsScalarPayload {
    static PvType read(doocs::EqData const& payload);
    static void write(doocs::EqData& payload, PvType const& value);
  };

  /********************************************************************************************************************/

  /// DOOCS array payload: the elements are in payload order, starting at index 0.
  template<typename PvType>
  struct DoocsArrayPayload {
    static PvType read(doocs::EqData const& payload, int index);
    /// Replace the elements of the payload by the accessor elements.
    static void write(doocs::EqData& payload, boost::shared_ptr<NDRegisterAccessor<PvType>> const& accessor);
  };

  /********************************************************************************************************************/

  /// DOOCS spectrum payload: the samples are held in d_spect_array_val. Only the samples are replaced, the spectrum
  /// metadata of the payload is kept.
  struct DoocsSpectrumPayload {
    /// Whether the payload carries a spectrum with the same sample count and sample values as the accessor.
    static bool matches(doocs::EqData const& payload, boost::shared_ptr<NDRegisterAccessor<float>> const& accessor);
    /// Replace the samples of the payload by the accessor values, keeping the spectrum metadata of the payload.
    static void writePayload(doocs::EqData& payload, boost::shared_ptr<NDRegisterAccessor<float>> const& accessor);
    /// Copy the payload samples to the accessor values.
    static void writePv(SPECTRUM const& spectrum, boost::shared_ptr<NDRegisterAccessor<float>> const& accessor);
    /// Replace the samples of the payload by the given values, keeping the spectrum metadata of the payload.
    static void writePayload(doocs::EqData& payload, std::span<float> values);
    /// Copy the payload samples to the given values.
    static void writePv(SPECTRUM const& spectrum, std::span<float> values);
    /// Replace the samples of the given spectrum buffer, keeping its metadata.
    static void writeValues(SPECTRUM& spectrum, std::span<float const> values);
  };

  /********************************************************************************************************************/

  /// DOOCS xy payload: one XY pair per sample, x_data from the x accessor and y_data from the y one.
  struct DoocsXyPayload {
    static bool matches(doocs::EqData const& payload, boost::shared_ptr<NDRegisterAccessor<float>> const& xAccessor,
        boost::shared_ptr<NDRegisterAccessor<float>> const& yAccessor);
    static void writePayload(doocs::EqData& payload, boost::shared_ptr<NDRegisterAccessor<float>> const& xAccessor,
        boost::shared_ptr<NDRegisterAccessor<float>> const& yAccessor);
    static void writePv(int length, XY const* xy, boost::shared_ptr<NDRegisterAccessor<float>> const& xAccessor,
        boost::shared_ptr<NDRegisterAccessor<float>> const& yAccessor);
    /// Fill the xy buffer of a D_xy property with one xy pair per sample, taken from the accessor values.
    static void fill(D_xy& property, int length, std::span<float const> xValues, std::span<float const> yValues);
  };

  /********************************************************************************************************************/

  /// DOOCS ifff payload: one IFFF with i1_data, f1_data, f2_data and f3_data.
  struct DoocsIfffPayload {
    static bool matches(doocs::EqData const& payload, int i1, float f1, float f2, float f3);
    static void writePayload(doocs::EqData& payload, int i1, float f1, float f2, float f3);
    static void writePv(IFFF const& ifff, int& i1, float& f1, float& f2, float& f3);
    /// Build the IFFF structure from the four component values.
    [[nodiscard]] static IFFF make(int i1, float f1, float f2, float f3);
  };

  /********************************************************************************************************************/

  /// DOOCS iiii payload: one IIII with the four components i1_data to i4_data.
  struct DoocsIiiiPayload {
    static bool matches(doocs::EqData const& payload, boost::shared_ptr<NDRegisterAccessor<int>> const& accessor);
    static void writePayload(doocs::EqData& payload, boost::shared_ptr<NDRegisterAccessor<int>> const& accessor);
    /// Write the four components of the DOOCS structure to the four elements of the given buffer.
    static void writePv(IIII const& iiii, std::span<int> values);
    /// Build the IIII structure from the four elements of the given buffer.
    [[nodiscard]] static IIII make(std::span<int const> values);
    /// Payload of a IIII structure, as the property writes it.
    static doocs::EqData payload(IIII const& iiii);
  };

  /********************************************************************************************************************/

  /// DOOCS image conversion: an ImgHeader followed by the row-major pixel data, the same layout as MappedDoocsImg in
  /// the DOOCS backend.
  struct DoocsImagePayload {
    /// Write the DOOCS image into the MappedImage of the process variable.
    static void writePv(OneDRegisterAccessor<uint8_t>& imageAccessor, IMH const& header, unsigned char const* body);
    /// Whether the MappedImage of the process variable equals the DOOCS image.
    static bool matches(OneDRegisterAccessor<uint8_t>& imageAccessor, IMH const& header, unsigned char const* body);
    /// Convert the MappedImage of the process variable to the DOOCS image header and body and store them in the
    /// payload, as the property sends them to DOOCS. Leaves the payload without image data when the format is unset.
    static void fromPv(OneDRegisterAccessor<uint8_t>& imageAccessor, IMH& header, doocs::EqData& payload);
  };

  /********************************************************************************************************************/

} // namespace ChimeraTK
