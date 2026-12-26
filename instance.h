#pragma once
#include <QCoreApplication>
#include <QPointer>
#include <QSharedMemory>

static QString penDotOrganization(){
    return qEnvironmentVariableIsSet("SN_PENDOT_APP")
        ? qEnvironmentVariable("SN_PENDOT_APP") : QStringLiteral("SpeedyNote");
}

// Each MainWindow listens on its own Windows named pipe instance, but its
// destructor also detaches the *shared* startup lock. Keep the mapping alive
// across that destructor, without a gap in which a second process could start.
static bool pinSingleInstance(){
    static QPointer<QSharedMemory> pin;
    if(!pin)pin=new QSharedMemory(penDotOrganization()+QStringLiteral("_SingleInstance"),
                                  QCoreApplication::instance());
    return pin->isAttached() || pin->attach(QSharedMemory::ReadOnly);
}
