#pragma once
#include <QByteArray>
#include <QString>
namespace msa {
struct Auth {
    int status = 401;
    QString subject;
    bool admin = false;
};
Auth authenticate(const QByteArray& authorization);
}
