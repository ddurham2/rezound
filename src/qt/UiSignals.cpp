#include "UiSignals.h"

#include <QCoreApplication>

UiSignals *UiSignals::get()
{
	static UiSignals *instance=nullptr;
	if(!instance)
	{
		instance=new UiSignals;
		instance->setParent(QCoreApplication::instance()); // deleted with the application
	}
	return instance;
}
