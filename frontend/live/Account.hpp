/******************************************************************************
    LiveStudio
    Copyright (C) 2026 ConsoftRix Ltd

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
******************************************************************************/

#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QString>

class QDialog;
class QMenu;
class QNetworkAccessManager;
class QNetworkReply;
class QTimer;
class QWidget;

namespace Live {

/* What the plan includes. */
struct Limits {
	bool service = true;
	bool listen = true;
	bool nigerian = true;
	int overlays = 100;
	int outputs = 100;
	int streams = 100;
};

/* The customer's sign-in and plan. A build without an account website has
 * neither, and everything is on. Limits are only looked at when something is
 * started: nothing that is on air ever stops because of a plan. */
class Account : public QObject {
	Q_OBJECT

public:
	static Account &Get();

	bool Available() const;
	bool SignedIn() const { return !secret.isEmpty(); }
	QString Email() const { return email; }
	QString Tier() const { return tier; }
	/* The plan that counts now, "Free" without one. Empty without a website. */
	QString PlanName() const;
	Limits Allowed() const;
	/* GET from the website's API, signed in. */
	QNetworkReply *Fetch(const QString &path);
	/* POST to it. Gives up when nothing came back for `patience` ms. */
	QNetworkReply *Post(const QString &path, const QByteArray &body, int patience = 20000);

	/* False if `allowed` is; then explains which plan has it. */
	bool Check(bool allowed, const QString &what, const QString &plan, QWidget *parent = nullptr);

	void FillMenu(QMenu *menu);
	void SignIn();
	void SignOut();
	void Refresh(bool tell = false);
	void OpenSite(const QString &path);

signals:
	void Changed();

private:
	explicit Account(QObject *parent);

	QNetworkAccessManager *network;
	QTimer *refresh;
	QTimer *poll;
	QPointer<QDialog> dialog;
	QPointer<QWidget> notice;
	QString deviceCode;
	QString secret;
	QString email;
	QString tier;
	QElapsedTimer siteOpened;
	qint64 ends = 0;
	qint64 expires = 0;
	Limits limits;

	void Poll();
	bool Accept(const QByteArray &license);
	void Forget();
	void Store(const QByteArray &license);
};

} // namespace Live
