// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QMap>
#include <QtCore/QMutex>

// ACF includes
#include <i2d/ICalibration2d.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imt2d/CCalibrationConverters.h>
#include <imt2d/CCalibrationMeasurements.h>
#include <GeneratedFiles/imt2dsdl/SDL/1.0/CPP/CalibrationMeasurement_fwd.h>
#include <GeneratedFiles/imt2dsdl/SDL/1.0/CPP/CalibrationMeasurement.h>


namespace imt2dgql
{


/**
	Calibrations for the display and exact measurements with the original calibrations
	(Sdl/imt2d/1.0/CalibrationMeasurement.sdl):
	- GetCalibration: the calibration as SDL Calibration2d (a LUT calibration as sampled grid) for the QML
	  GraphicsCalibration2d;
	- TransformPositions, MeasureDistances: positions and distances with i2d::ITransformation2d::EM_EXACT
	  (imt2d::CCalibrationMeasurements).
	The calibrations are the objects of the calibration collection (the calibration ID is the object ID); an object
	must implement i2d::ICalibration2d. The most recently used calibrations stay loaded (MaxCachedCalibrations).
*/
class CCalibrationControllerComp: public sdl::V1_0::imt2d::CCalibrationMeasurementGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imt2d::CCalibrationMeasurementGqlHandlerCompBase BaseClass;

	static constexpr int DefaultMaxCachedCalibrations	= 8;
	static constexpr int DefaultMaxPositionsPerRequest	= 10000;

	I_BEGIN_COMPONENT(CCalibrationControllerComp);
		I_ASSIGN(m_calibrationCollectionCompPtr, "CalibrationCollection", "Collection of the calibrations (objects implementing i2d::ICalibration2d)", true, "CalibrationCollection");
		I_ASSIGN(m_maxCachedCalibrationsAttrPtr, "MaxCachedCalibrations", "Number of calibrations kept loaded", true, DefaultMaxCachedCalibrations);
		I_ASSIGN(m_maxPositionsPerRequestAttrPtr, "MaxPositionsPerRequest", "Maximum number of positions or lines in one request", true, DefaultMaxPositionsPerRequest);
		I_ASSIGN(m_lutGridStepAttrPtr, "LutGridStep", "Default step of the LUT grid of GetCalibration in pixels", true, imt2d::CCalibrationConverters::DefaultLutGridStep);
	I_END_COMPONENT;

protected:
	// reimplemented (sdl::V1_0::imt2d::CCalibrationMeasurementGqlHandlerCompBase)
	virtual sdl::V1_0::imt2d::CCalibration2d OnGetCalibration(
				const sdl::V1_0::imt2d::CGetCalibrationGqlRequest& getCalibrationRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imt2d::CTransformedPositions OnTransformPositions(
				const sdl::V1_0::imt2d::CTransformPositionsGqlRequest& transformPositionsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imt2d::CMeasuredDistances OnMeasureDistances(
				const sdl::V1_0::imt2d::CMeasureDistancesGqlRequest& measureDistancesRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

	/**
		The calibration of the collection object, loaded on demand; null with an error message if there is none.
		The returned data keeps the calibration alive.
	*/
	imtbase::IObjectCollection::DataPtr GetCalibrationData(const QByteArray& calibrationId, QString& errorMessage) const;

	bool CheckPositionsCount(int count, QString& errorMessage) const;

	static imt2d::CCalibrationMeasurements::Direction GetDirection(sdl::V1_0::imt2d::CalibrationDirection direction);

private:
	mutable QMutex m_calibrationsMutex;
	mutable QMap<QByteArray, imtbase::IObjectCollection::DataPtr> m_loadedCalibrations;
	mutable QByteArrayList m_calibrationsOrder; // the least recently used first

	I_REF(imtbase::IObjectCollection, m_calibrationCollectionCompPtr);
	I_ATTR(int, m_maxCachedCalibrationsAttrPtr);
	I_ATTR(int, m_maxPositionsPerRequestAttrPtr);
	I_ATTR(int, m_lutGridStepAttrPtr);
};


} // namespace imt2dgql


