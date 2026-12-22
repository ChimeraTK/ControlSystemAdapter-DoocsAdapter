// SPDX-FileCopyrightText: Deutsches Elektronen-Synchrotron DESY, MSK, ChimeraTK Project <chimeratk-support@desy.de>
// SPDX-License-Identifier: LGPL-3.0-or-later

#include "DoocsIfff.h"

#include "DoocsAdapter.h"
#include "DoocsPayload.h"
#include "DoocsUpdater.h"

#include <ChimeraTK/Exception.h>
#include <ChimeraTK/OneDRegisterAccessor.h>
#include <ChimeraTK/ScalarRegisterAccessor.h>

#include <doocs/EventId.h>

#include <utility>

namespace ChimeraTK {

  /********************************************************************************************************************/

  DoocsIfff::DoocsIfff(EqFct* eqFct, std::string const& doocsPropertyName,
      boost::shared_ptr<NDRegisterAccessor<int>> i1Value, boost::shared_ptr<NDRegisterAccessor<float>> f1Value,
      boost::shared_ptr<NDRegisterAccessor<float>> f2Value, boost::shared_ptr<NDRegisterAccessor<float>> f3Value,
      DoocsUpdater& updater, DataConsistencyGroup::MatchingMode matchingMode)
  : D_ifff(eqFct, doocsPropertyName), PropertyBase(doocsPropertyName, updater, matchingMode),
    _i1Value(std::move(i1Value)), _f1Value(std::move(f1Value)), _f2Value(std::move(f2Value)),
    _f3Value(std::move(f3Value)) {
    checkSourceConsistency();
    registerIfffSources();
  }

  /********************************************************************************************************************/

  // Constructor without history
  DoocsIfff::DoocsIfff(std::string const& doocsPropertyName, EqFct* eqFct,
      boost::shared_ptr<NDRegisterAccessor<int>> i1Value, boost::shared_ptr<NDRegisterAccessor<float>> f1Value,
      boost::shared_ptr<NDRegisterAccessor<float>> f2Value, boost::shared_ptr<NDRegisterAccessor<float>> f3Value,
      DoocsUpdater& updater, DataConsistencyGroup::MatchingMode matchingMode)
  : D_ifff(doocsPropertyName, eqFct), PropertyBase(doocsPropertyName, updater, matchingMode),
    _i1Value(std::move(i1Value)), _f1Value(std::move(f1Value)), _f2Value(std::move(f2Value)),
    _f3Value(std::move(f3Value)) {
    checkSourceConsistency();
    registerIfffSources();
  }

  /********************************************************************************************************************/

  void DoocsIfff::checkSourceConsistency() {
    bool areAllSourcesWritable =
        (_i1Value.isWriteable() && _f1Value.isWriteable() && _f2Value.isWriteable() && _f3Value.isWriteable());
    _isWriteable = areAllSourcesWritable;
    bool areAllSourcesReadOnly =
        (_i1Value.isReadOnly() && _f1Value.isReadOnly() && _f2Value.isReadOnly() && _f3Value.isReadOnly());

    if(!areAllSourcesWritable && !areAllSourcesReadOnly) {
      throw ChimeraTK::logic_error("Doocs Adapter IFFF configuration Error: some IFFF sources are not writable");
    }
    if(areAllSourcesReadOnly) {
      this->set_ro_access();
    }
  }

  /********************************************************************************************************************/

  void DoocsIfff::registerIfffSources() {
    registerVariable(_i1Value);
    registerVariable(_f1Value);
    registerVariable(_f2Value);
    registerVariable(_f3Value);
    _outputVarForVersionNum = &_i1Value;
  }

  /********************************************************************************************************************/

  void DoocsIfff::updateDoocsBuffer(const TransferElementID& transferElementId) {
    if(!updateConsistency(transferElementId)) {
      return;
    }

    bool storeInHistory = true;
    auto archiverStatus = ArchiveStatus::sts_ok;
    if(_i1Value.dataValidity() != ChimeraTK::DataValidity::ok ||
        _f1Value.dataValidity() != ChimeraTK::DataValidity::ok ||
        _f2Value.dataValidity() != ChimeraTK::DataValidity::ok ||
        _f3Value.dataValidity() != ChimeraTK::DataValidity::ok) {
      if(this->d_error()) {
        // data are already invalid, do not store in history
        storeInHistory = false;
      }

      archiverStatus = ArchiveStatus::sts_err;
      this->d_error(stale_data);
    }
    else {
      this->d_error(no_error);
    }

    IFFF ifff{};
    ifff.i1_data = static_cast<int>(_i1Value);
    ifff.f1_data = static_cast<float>(_f1Value);
    ifff.f2_data = static_cast<float>(_f2Value);
    ifff.f3_data = static_cast<float>(_f3Value);

    doocs::Timestamp timestamp = correctDoocsTimestamp();
    if(_macroPulseNumberSource.isInitialised()) {
      this->set_mpnum(_macroPulseNumberSource);
    }
    // We should also checked if data should be stored (flag storeInHistory). Invalid data should NOT be stored except
    // first invalid data point. (https://github.com/ChimeraTK/ControlSystemAdapter-DoocsAdapter/issues/40)
    if(this->get_histPointer() && storeInHistory) {
      /*FIXME: This set_and_archive does not support the timestamp yet (only sec and msec, and I guess m is milli?)*/
      /*FIXME: This set_and_archive does not support eventIDs yet */
      this->set_and_archive(&ifff, archiverStatus, 0, 0 /*msec*/);
    }
    else {
      this->set_value(&ifff);
    }
    // Note, I guess above will in future look something like this:
    // doocs::EventId eventid(_macroPulseNumberSource->accessData(0));
    // this->set_value(ifff, timestamp, eventid, archiverStatus);
    // because the feature "do not store invalid data in history" is effectively lost
    // when set_value() now also stores to history.
    // However, currently it does _not_ yet.

    sendAsync(timestamp);
  }

  /********************************************************************************************************************/

  void DoocsIfff::set(EqAdr* eqAdr, doocs::EqData* data1, doocs::EqData* data2, EqFct* eqFct) {
    D_ifff::set(eqAdr, data1, data2, eqFct); // inherited functionality fill the local doocs buffer
    if(_macroPulseNumberSource.isInitialised()) {
      this->set_mpnum(_macroPulseNumberSource);
    }
    sendToApplication(true);

    sendAsync(getTimestamp());
  }

  /********************************************************************************************************************/

  void DoocsIfff::auto_init() {
    D_ifff::auto_init(); // inherited functionality fill the local doocs buffer

    // apply description/unit metadata after the .conf file has been loaded, so that the values provided here win
    applyDescriptionUnits(this->get_histPointer());

    if(_isWriteable) {
      sendToApplication(false);
    }
  }

  /********************************************************************************************************************/

  void DoocsIfff::sendToApplication(bool getLock) {
    IFFF* ifff = value();
    if(ifff == nullptr) {
      return;
    }
    int i1 = 0;
    float f1 = 0;
    float f2 = 0;
    float f3 = 0;
    DoocsIfffPayload::writePv(*ifff, i1, f1, f2, f3);
    _i1Value = i1;
    _f1Value = f1;
    _f2Value = f2;
    _f3Value = f3;

    // write all with the same version number
    auto timestamp = DoocsIfff::get_timestamp().to_time_point();
    VersionNumber v(timestamp);
    _i1Value.write(v);
    _f1Value.write(v);
    _f2Value.write(v);
    _f3Value.write(v);

    updateOthers(getLock);
  }

  /********************************************************************************************************************/

} // namespace ChimeraTK
