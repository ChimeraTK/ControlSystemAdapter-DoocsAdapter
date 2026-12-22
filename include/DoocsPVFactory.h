// SPDX-FileCopyrightText: Deutsches Elektronen-Synchrotron DESY, MSK, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later
#pragma once

#include "DoocsUpdater.h"
#include "PropertyDescription.h"

#include <ChimeraTK/ControlSystemAdapter/ControlSystemPVManager.h>
#include <ChimeraTK/ControlSystemAdapter/ProcessVariable.h>
#include <ChimeraTK/TypeChangingDecorator.h>

#include <boost/noncopyable.hpp>
#include <boost/shared_ptr.hpp>

#include <eq_fct.h>

namespace ChimeraTK {

  /**
   * The DoocsProcessVariableFactory creates Doocs variables (D_fct) from
   * ChimeraTK::ProcessVariables.
   */
  class DoocsPVFactory : boost::noncopyable {
   public:
    /**
     * The constructor needs a pointer to the EqFct. It is designed to be used
     * inside the EqFct, so the 'this' pointer will be given. As it is not
     * copyable this is ok.
     */
    DoocsPVFactory(EqFct* eqFct, DoocsUpdater& updater);

    boost::shared_ptr<D_fct> create(std::shared_ptr<PropertyDescription> const& propertyDescription);

    /// Return the DOOCS data type the description maps to. The process variable type and sample count are passed
    /// in already resolved, so the process variable is not resolved or routed again. This is the single owner of
    /// the type mapping: create() uses the same mapping.
    static int expectedDoocsDataType(
        PropertyDescription const& description, std::type_info const& valueType, size_t nSamples);

   protected:
    EqFct* _eqFct; //< The EqFct which is holding the factory. Needed in the
                   // constructor of the doocs properties.
    DoocsUpdater& _updater;

    // create the DOOCS property. Note: DOOCS_T is only used for scalar
    // properties, not for arrays!
    template<class T, class DOOCS_T>
    typename boost::shared_ptr<D_fct> createDoocsScalar(
        AutoPropertyDescription const& propertyDescription, DecoratorType decoratorType);
    /// @todo FIXME: use SpectrumDescription here
    boost::shared_ptr<D_fct> createDoocsSpectrum(SpectrumDescription const& spectrumDescription);
    boost::shared_ptr<D_fct> createDoocsImage(ImageDescription const& imageDescription);

    boost::shared_ptr<D_fct> createXy(XyDescription const& xyDescription);
    boost::shared_ptr<D_fct> createIfff(IfffDescription const& ifffDescription);
    boost::shared_ptr<D_fct> createIiii(const IiiiDescription& iiiiDescription);

    boost::shared_ptr<D_fct> createDoocsArray(std::shared_ptr<AutoPropertyDescription> const& propertyDescription);

    template<class DOOCS_PRIMITIVE_T, class DOOCS_T>
    boost::shared_ptr<D_fct> typedCreateDoocsArray(AutoPropertyDescription const& propertyDescription);

    boost::shared_ptr<D_fct> autoCreate(std::shared_ptr<PropertyDescription> const& propertyDescription);

    template<class DOOCS_SCALAR_T, class DOOCS_PRIMARY_T, class DOOCS_ARRAY_T, class DOOCS_ARRAY_PRIMITIVE_T>
    boost::shared_ptr<D_fct> typedCreateScalarOrArray(const std::type_info& valueType, ProcessVariable& processVariable,
        AutoPropertyDescription const& propertyDescription, DecoratorType decoratorType);
  };

} // namespace ChimeraTK
