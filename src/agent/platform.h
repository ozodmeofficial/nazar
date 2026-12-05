// Agent uchun platformaga xos amallar.
#pragma once

#include <QString>
#include <QStringList>

namespace nazar::platform {

bool power(const QString& action);   // "shutdown" | "reboot" | "logoff"
bool setAutostart(bool enabled);     // foydalanuvchi tizimga kirganda agentni ishga tushirish
bool isAutostartEnabled();
bool runProgram(const QString& program, const QStringList& args);
bool openUrl(const QString& url);

} // namespace nazar::platform
