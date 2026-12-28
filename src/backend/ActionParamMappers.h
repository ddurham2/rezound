#ifndef __Mappers_H__
#define __Mappers_H__

#include "AActionParamMapper.h"

#include <math.h>
#include "../backend/unit_conv.h"

class CActionParamMapper_linear : public AActionParamMapper
{
public:
	CActionParamMapper_linear(double _defaultValue,int _defaultScalar,int _minScalar=0,int _maxScalar=0) :
		AActionParamMapper(_defaultValue,_defaultScalar,_minScalar,_maxScalar),
		doFloor(false)
	{
	}

	~CActionParamMapper_linear() override {}

	void floorTheValue(bool _doFloor) { doFloor=_doFloor; }

	double interpretValue(const double x) override
	{ // [0,1] -> [0,s] 
		if(doFloor)
			return floor(x*getScalar());
		else
			return x*getScalar();
	}

	double uninterpretValue(const double x) override
	{ // [0,s] -> [0,1] 
		if(doFloor)
			return floor(x)/getScalar();
		else
			return x/getScalar();
	}

private:
	bool doFloor; // could make this a math.h function pointer so I could pass round, floor, ceil, etc???
};

// maps the unit range to [-scalar,scalar]
class CActionParamMapper_linear_bipolar : public AActionParamMapper
{
public:
	CActionParamMapper_linear_bipolar(double _defaultValue,int _defaultScalar,int _maxScalar) :
		AActionParamMapper(_defaultValue,_defaultScalar,1,_maxScalar),
		mul(1.0)
	{
	}

	void setMultiplier(double _mul) { mul=_mul; }


	~CActionParamMapper_linear_bipolar() override {}

	double interpretValue(const double x) override
	{ // [0,1] -> [-s,s]*mul
		return unitRange_to_otherRange_linear(x,-getScalar(),getScalar())*mul;
	}

	double uninterpretValue(const double x) override
	{ // [-s,s]*mul -> [0,1] 
		return otherRange_to_unitRange_linear(x/mul,-getScalar(),getScalar());
	}

private:
	double mul;
};

// same as CActionParamMapper_linear_range below except the value will be multipled by the scalar
class CActionParamMapper_linear_range_scaled : public AActionParamMapper
{
public:
	CActionParamMapper_linear_range_scaled(double _defaultValue,double _minValue,double _maxValue,int _defaultScalar,int _minScalar,int _maxScalar) :
		AActionParamMapper(_defaultValue,_defaultScalar,_minScalar,_maxScalar),
		minValue(_minValue),
		maxValue(_maxValue),
		doFloor(false)
	{
	}

	~CActionParamMapper_linear_range_scaled() override {}

	void floorTheValue(bool _doFloor) { doFloor=_doFloor; }

	double interpretValue(const double x) override
	{ // [0,1] -> [minValue,maxValue]*scalar 
		if(doFloor)
			return floor(unitRange_to_otherRange_linear(x,minValue,maxValue)*getScalar());
		else
			return unitRange_to_otherRange_linear(x,minValue,maxValue)*getScalar();
	}

	double uninterpretValue(const double x) override
	{ // [minValue,maxValue]*scalar -> [0,1] 
		if(doFloor)
			return otherRange_to_unitRange_linear(floor(x)/getScalar(),minValue,maxValue);
		else
			return otherRange_to_unitRange_linear(x/getScalar(),minValue,maxValue);
	}

private:
	const double minValue,maxValue;
	bool doFloor; // could make this a math.h function pointer so I could pass round, floor, ceil, etc???
};

// maps the unit range to the given min and max values
class CActionParamMapper_linear_range : public CActionParamMapper_linear_range_scaled
{
public:
	CActionParamMapper_linear_range(double _defaultValue,double _minValue,double _maxValue) :
		CActionParamMapper_linear_range_scaled(_defaultValue,_minValue,_maxValue,1,0,0)
	{
	}

	~CActionParamMapper_linear_range() override {}
};

// maps the unit range to [min,scalar]
class CActionParamMapper_linear_min_to_scalar : public AActionParamMapper
{
public:
	CActionParamMapper_linear_min_to_scalar(double _defaultValue,double _minValue,int _defaultScalar,int _minScalar,int _maxScalar) :
		AActionParamMapper(_defaultValue,_defaultScalar,_minScalar,_maxScalar),
		minValue(_minValue),
		doFloor(false)
	{
	}

	~CActionParamMapper_linear_min_to_scalar() override {}

	void floorTheValue(bool _doFloor) { doFloor=_doFloor; }

	double interpretValue(const double x) override
	{ // [0,1] -> [minValue,scalar]
		if(doFloor)
			return floor(unitRange_to_otherRange_linear(x,minValue,getScalar()));
		else
			return unitRange_to_otherRange_linear(x,minValue,getScalar());
	}

	double uninterpretValue(const double x) override
	{ // [minValue,scalar] -> [0,1] 
		if(doFloor)
			return otherRange_to_unitRange_linear(x,minValue,getScalar());
		else
			return otherRange_to_unitRange_linear(x,minValue,getScalar());
	}

private:
	const double minValue;
	bool doFloor;
};

// same as CActionParamMapper_linear_range except the path from minValue to maxValue follows the curve shape: x^2 where x:[0,1] 
class CActionParamMapper_parabola_range : public AActionParamMapper
{ // ??? if I create a "CActionParamMapper_parabola_range_scaled" (like I did with linear) then make this class derive from it
public:
	CActionParamMapper_parabola_range(double _defaultValue,double _minValue,double _maxValue) :
		AActionParamMapper(_defaultValue),
		minValue(_minValue),
		maxValue(_maxValue)
	{
	}

	~CActionParamMapper_parabola_range() override {}

	double interpretValue(const double x) override
	{ // [0,1] -> [minValue,maxValue] 
		return unitRange_to_otherRange_linear(unitRange_to_unitRange_squared(x),minValue,maxValue);
	}

	double uninterpretValue(const double x) override
	{ // [minValue,maxValue] -> [0,1] 
		return unitRange_to_unitRange_unsquared(otherRange_to_unitRange_linear(x,minValue,maxValue));
	}

private:
	const double minValue,maxValue;
};

/* 'recipsym' means reciprocally symetric as the range of the function is reciprocally symetric around 1 */
class CActionParamMapper_recipsym : public AActionParamMapper
{
public:
	CActionParamMapper_recipsym(double _defaultValue,int _defaultScalar,int _minScalar,int _maxScalar) :
		AActionParamMapper(_defaultValue,_defaultScalar,_minScalar,_maxScalar)
	{
	}

	~CActionParamMapper_recipsym() override {}

	double interpretValue(const double x) override
	{ // [0,1] -> [1/s,s] 
		return unitRange_to_recipsymRange_exp(x,getScalar());
	}

	double uninterpretValue(const double x) override
	{ // [1/s,s] -> [0,1] 
		return recipsymRange_to_unitRange_exp(x,getScalar());
	}
};

class CActionParamMapper_dBFS : public AActionParamMapper
{
public:
	CActionParamMapper_dBFS(double _defaultValue) :
		AActionParamMapper(_defaultValue)
	{
	}

	~CActionParamMapper_dBFS() override {}

	double interpretValue(const double x) override
	{ // [0,1] -> [-inf,0]
		return amp_to_dBFS(x,1.0);
	}

	double uninterpretValue(const double x) override
	{ // [-inf,0] -> [0,1] 
		return dBFS_to_amp(x,1.0);
	}
};


#endif
