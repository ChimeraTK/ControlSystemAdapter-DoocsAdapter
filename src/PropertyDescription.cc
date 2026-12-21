// SPDX-FileCopyrightText: Deutsches Elektronen-Synchrotron DESY, MSK, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "PropertyDescription.h"

#include <ChimeraTK/Exception.h>

#include <eq_types.h>

#include <typeinfo>

namespace ChimeraTK {

  /********************************************************************************************************************/

  /// DOOCS data type the factory creates for a single-sample value of the given auto description data type.
  static int scalarTypeFor(AutoPropertyDescription::DataType dataType) {
    switch(dataType) {
      case AutoPropertyDescription::DataType::Byte:
      case AutoPropertyDescription::DataType::Short:
      case AutoPropertyDescription::DataType::Int:
      case AutoPropertyDescription::DataType::Void:
        return DATA_INT;
      case AutoPropertyDescription::DataType::Float:
        return DATA_FLOAT;
      case AutoPropertyDescription::DataType::Double:
        return DATA_DOUBLE;
      case AutoPropertyDescription::DataType::Bool:
        return DATA_BOOL;
      case AutoPropertyDescription::DataType::Long:
      case AutoPropertyDescription::DataType::Auto:
        break;
    }
    throw ChimeraTK::logic_error("DoocsPVFactory does not implement a data type it should!");
  }

  /********************************************************************************************************************/

  /// DOOCS data type the factory creates for an array value of the given auto description data type.
  static int arrayTypeFor(AutoPropertyDescription::DataType dataType) {
    switch(dataType) {
      case AutoPropertyDescription::DataType::Byte:
        return DATA_A_BYTE;
      case AutoPropertyDescription::DataType::Short:
        return DATA_A_SHORT;
      case AutoPropertyDescription::DataType::Int:
      case AutoPropertyDescription::DataType::Bool:
      case AutoPropertyDescription::DataType::Void:
        return DATA_A_INT;
      case AutoPropertyDescription::DataType::Long:
        return DATA_A_LONG;
      case AutoPropertyDescription::DataType::Float:
        return DATA_A_FLOAT;
      case AutoPropertyDescription::DataType::Double:
        return DATA_A_DOUBLE;
      case AutoPropertyDescription::DataType::Auto:
        break;
    }
    throw ChimeraTK::logic_error("DoocsPVFactory does not implement a data type it should!");
  }

  /********************************************************************************************************************/

  int expectedDoocsDataType(const PropertyDescription& description, const std::type_info& valueType, size_t nSamples) {
    const std::type_info& requestedType = typeid(description);
    if(requestedType == typeid(SpectrumDescription)) {
      return DATA_SPECTRUM;
    }
    if(requestedType == typeid(ImageDescription)) {
      return DATA_IMAGE;
    }
    if(requestedType == typeid(XyDescription)) {
      return DATA_A_XY;
    }
    if(requestedType == typeid(IfffDescription)) {
      return DATA_IFFF;
    }
    if(requestedType == typeid(IiiiDescription)) {
      return DATA_IIII;
    }
    if(requestedType != typeid(AutoPropertyDescription)) {
      throw ChimeraTK::logic_error("expectedDoocsDataType does not support this property description type.");
    }

    const auto* autoDescription = dynamic_cast<const AutoPropertyDescription*>(&description);
    if(autoDescription == nullptr) {
      throw ChimeraTK::logic_error("expectedDoocsDataType does not support this property description type.");
    }
    AutoPropertyDescription::DataType dataType = autoDescription->dataType;
    if(dataType == AutoPropertyDescription::DataType::Auto) {
      if(valueType == typeid(std::string)) {
        // The factory maps strings to DTextUnifier (DATA_TEXT), never to an array.
        if(nSamples != 1) {
          throw ChimeraTK::logic_error("String process variables cannot be mapped to arrays.");
        }
        return DATA_TEXT;
      }
      AutoPropertyDescription derived;
      derived.deriveType(valueType);
      dataType = derived.dataType;
    }

    if(dataType == AutoPropertyDescription::DataType::Long) {
      // D_longarray is the only property type the factory creates for long values, also for a single sample.
      return DATA_A_LONG;
    }
    if(dataType == AutoPropertyDescription::DataType::Auto) {
      throw ChimeraTK::logic_error("DoocsPVFactory does not implement a data type it should!");
    }
    if(nSamples == 1) {
      return scalarTypeFor(dataType);
    }
    return arrayTypeFor(dataType);
  }

  /********************************************************************************************************************/

} // namespace ChimeraTK
