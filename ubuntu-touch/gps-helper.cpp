// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

/* Sends the position of the phone to XCSoar as NMEA.  Qt Positioning
   reads it from the Lomiri location service, which the "location"
   policy group of the AppArmor profile allows.  XCSoar connects to
   127.0.0.1 as a TCP client: device A of the first profile (see
   launcher.c).  The GPS is on only while XCSoar is connected. */

#include <QCoreApplication>
#include <QGeoPositionInfoSource>
#include <QHostAddress>
#include <QList>
#include <QTcpServer>
#include <QTcpSocket>
#include <cmath>
#include <cstdio>

static constexpr quint16 PORT = 10110; // the usual port of NMEA over IP

static QByteArray
Sentence(const QByteArray &body)
{
  unsigned char checksum = 0;
  for (const char c : body)
    checksum ^= (unsigned char)c;

  char tail[8];
  snprintf(tail, sizeof(tail), "*%02X\r\n", checksum);
  return "$" + body + QByteArray(tail);
}

/* "ddmm.mmmm,N" or "dddmm.mmmm,E" */
static QByteArray
Angle(double degrees, int degree_digits, char positive, char negative)
{
  const char hemisphere = degrees < 0 ? negative : positive;
  /* in units of 1/10000 minute, so rounding never gives 60 minutes */
  const long long total = std::llround(std::fabs(degrees) * 600000);

  char buffer[32];
  snprintf(buffer,
           sizeof(buffer),
           "%0*lld%02lld.%04lld,%c",
           degree_digits,
           total / 600000,
           total / 10000 % 60,
           total % 10000,
           hemisphere);
  return buffer;
}

static QByteArray
Attribute(const QGeoPositionInfo &info,
          QGeoPositionInfo::Attribute attribute,
          double factor)
{
  if (!info.hasAttribute(attribute)) return QByteArray();

  return QByteArray::number(info.attribute(attribute) * factor, 'f', 1);
}

/* RMC carries the position, speed and track; GGA the altitude. */
static QByteArray
ToNMEA(const QGeoPositionInfo &info)
{
  QDateTime time = info.timestamp().toUTC();
  if (!time.isValid()) time = QDateTime::currentDateTimeUtc();

  const QGeoCoordinate &coordinate = info.coordinate();
  const QByteArray utc      = time.toString("hhmmss.zzz").left(9).toLatin1();
  const QByteArray position = Angle(coordinate.latitude(), 2, 'N', 'S') + "," +
                              Angle(coordinate.longitude(), 3, 'E', 'W');
  const QByteArray knots =
    Attribute(info, QGeoPositionInfo::GroundSpeed, 3600. / 1852.);
  const QByteArray track = Attribute(info, QGeoPositionInfo::Direction, 1);
  const QByteArray altitude =
    coordinate.type() == QGeoCoordinate::Coordinate3D
      ? QByteArray::number(coordinate.altitude(), 'f', 1)
      : QByteArray();

  return Sentence("GPRMC," + utc + ",A," + position + "," + knots + "," +
                  track + "," + time.toString("ddMMyy").toLatin1() + ",,,A") +
         Sentence("GPGGA," + utc + "," + position + ",1,,," + altitude +
                  ",M,,M,,");
}

int
main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);

  QGeoPositionInfoSource *source =
    QGeoPositionInfoSource::createDefaultSource(&app);
  if (source == nullptr) {
    fprintf(stderr, "gps-helper: no Qt Positioning source\n");
    return EXIT_FAILURE;
  }

  QTcpServer server;
  if (!server.listen(QHostAddress::LocalHost, PORT)) {
    fprintf(stderr,
            "gps-helper: cannot listen on port %u: %s\n",
            PORT,
            qPrintable(server.errorString()));
    return EXIT_FAILURE;
  }

  QList<QTcpSocket *> clients;

  QObject::connect(&server, &QTcpServer::newConnection, [&]() {
    while (QTcpSocket *client = server.nextPendingConnection()) {
      clients.append(client);
      QObject::connect(client, &QTcpSocket::disconnected, [&, client]() {
        clients.removeOne(client);
        client->deleteLater();
        if (clients.isEmpty()) source->stopUpdates();
      });
    }

    source->setUpdateInterval(1000);
    source->startUpdates();
  });

  QObject::connect(source,
                   &QGeoPositionInfoSource::positionUpdated,
                   [&](const QGeoPositionInfo &info) {
                     const QByteArray nmea = ToNMEA(info);
                     for (QTcpSocket *client : clients)
                       client->write(nmea);
                   });

  QObject::connect(
    source,
    QOverload<QGeoPositionInfoSource::Error>::of(
      &QGeoPositionInfoSource::error),
    [](QGeoPositionInfoSource::Error error) {
      fprintf(stderr, "gps-helper: Qt Positioning error %d\n", int(error));
    });

  return app.exec();
}
