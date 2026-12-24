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

#include "Account.hpp"

#include <OBSApp.hpp>
#include <qt-wrappers.hpp>
#include <widgets/OBSBasic.hpp>

#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPushButton>
#include <QSaveFile>
#include <QSysInfo>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include <dpapi.h>
#else
#include <psa/crypto.h>
#endif

#include "moc_Account.cpp"

/* Set when building for customers, see frontend/cmake/live-studio.cmake. */
#ifndef LIVE_ACCOUNT_URL
#define LIVE_ACCOUNT_URL ""
#endif
#ifndef LIVE_ACCOUNT_KEY
#define LIVE_ACCOUNT_KEY ""
#endif

namespace Live {

static const QString kSite = QStringLiteral(LIVE_ACCOUNT_URL);

/* Free: recording, scenes, one stream and one overlay. */
static constexpr Limits kNoPlan{false, false, false, 1, 0, 1};

/* ECDSA P-256 over SHA-256, with the key as X and Y in hex. */
static bool SignatureValid(const QByteArray &data, const QByteArray &signature)
{
#ifdef _WIN32
	const QByteArray point = QByteArray::fromHex(LIVE_ACCOUNT_KEY);
	if (point.size() != 64 || signature.size() != 64) {
		return false;
	}
	const BCRYPT_ECCKEY_BLOB header{BCRYPT_ECDSA_PUBLIC_P256_MAGIC, 32};
	QByteArray blob(reinterpret_cast<const char *>(&header), sizeof(header));
	blob += point;
	QByteArray hash = QCryptographicHash::hash(data, QCryptographicHash::Sha256);
	QByteArray copy = signature;

	BCRYPT_ALG_HANDLE algorithm = nullptr;
	BCRYPT_KEY_HANDLE key = nullptr;
	bool valid = false;
	if (BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0))) {
		if (BCRYPT_SUCCESS(BCryptImportKeyPair(algorithm, nullptr, BCRYPT_ECCPUBLIC_BLOB, &key,
						       reinterpret_cast<PUCHAR>(blob.data()), ULONG(blob.size()), 0))) {
			valid = BCRYPT_SUCCESS(BCryptVerifySignature(key, nullptr, reinterpret_cast<PUCHAR>(hash.data()),
								     ULONG(hash.size()),
								     reinterpret_cast<PUCHAR>(copy.data()),
								     ULONG(copy.size()), 0));
			BCryptDestroyKey(key);
		}
		BCryptCloseAlgorithmProvider(algorithm, 0);
	}
	return valid;
#else
	const QByteArray point = QByteArray::fromHex(LIVE_ACCOUNT_KEY);
	if (point.size() != 64 || signature.size() != 64 || psa_crypto_init() != PSA_SUCCESS) {
		return false;
	}
	/* 4 marks a point that is written out in full. */
	const QByteArray full = QByteArray(1, 4) + point;
	const auto bytes = [](const QByteArray &array) {
		return reinterpret_cast<const uint8_t *>(array.constData());
	};
	const psa_algorithm_t algorithm = PSA_ALG_ECDSA(PSA_ALG_SHA_256);
	psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
	psa_set_key_type(&attributes, PSA_KEY_TYPE_ECC_PUBLIC_KEY(PSA_ECC_FAMILY_SECP_R1));
	psa_set_key_bits(&attributes, 256);
	psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_VERIFY_MESSAGE);
	psa_set_key_algorithm(&attributes, algorithm);
	psa_key_id_t key = 0;
	if (psa_import_key(&attributes, bytes(full), size_t(full.size()), &key) != PSA_SUCCESS) {
		return false;
	}
	const bool valid = psa_verify_message(key, algorithm, bytes(data), size_t(data.size()), bytes(signature),
					      size_t(signature.size())) == PSA_SUCCESS;
	psa_destroy_key(key);
	return valid;
#endif
}

/* Readable by this user only. Windows encrypts it; elsewhere the file belongs to the user, see Save. */
static QByteArray Seal(QByteArray data, bool open)
{
#ifdef _WIN32
	DATA_BLOB in{DWORD(data.size()), reinterpret_cast<BYTE *>(data.data())};
	DATA_BLOB out{};
	const BOOL done = open ? CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)
			       : CryptProtectData(&in, L"LiveStudio account", nullptr, nullptr, nullptr,
						  CRYPTPROTECT_UI_FORBIDDEN, &out);
	if (data.isEmpty() || !done) {
		return {};
	}
	QByteArray result(reinterpret_cast<char *>(out.pbData), int(out.cbData));
	LocalFree(out.pbData);
	return result;
#else
	(void)open;
	return data;
#endif
}

static QString FilePath()
{
	BPtr<char> path = GetAppConfigPathPtr("live-studio/account.dat");
	return QT_UTF8(path);
}

Account &Account::Get()
{
	static QPointer<Account> account;
	if (!account) {
		account = new Account(qApp);
	}
	return *account;
}

Account::Account(QObject *parent) : QObject(parent)
{
	network = new QNetworkAccessManager(this);
	network->setTransferTimeout(20000);
	refresh = new QTimer(this);
	refresh->setInterval(6 * 60 * 60 * 1000);
	connect(refresh, &QTimer::timeout, this, [this] { Refresh(); });
	poll = new QTimer(this);
	connect(poll, &QTimer::timeout, this, &Account::Poll);
	if (!Available()) {
		return;
	}
	/* A plan bought in the browser is there when the customer comes back. */
	connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
		if (state == Qt::ApplicationActive && siteOpened.isValid() && !siteOpened.hasExpired(30 * 60 * 1000)) {
			Refresh();
		}
	});
	QFile file(FilePath());
	if (file.open(QIODevice::ReadOnly)) {
		const QJsonObject saved = QJsonDocument::fromJson(Seal(file.readAll(), true)).object();
		secret = saved["secret"].toString();
		if (!secret.isEmpty()) {
			Accept(saved["license"].toString().toLatin1());
			QTimer::singleShot(3000, this, [this] { Refresh(); });
			refresh->start();
		}
	}
}

bool Account::Available() const
{
	return !kSite.isEmpty();
}

Limits Account::Allowed() const
{
	if (!Available()) {
		return {};
	}
	return SignedIn() && QDateTime::currentSecsSinceEpoch() < expires ? limits : kNoPlan;
}

QString Account::PlanName() const
{
	if (!Available()) {
		return {};
	}
	const bool paid = SignedIn() && QDateTime::currentSecsSinceEpoch() < expires && !tier.isEmpty() && tier != "None";
	return paid ? tier : tr("Free");
}

bool Account::Check(bool allowed, const QString &what, const QString &plan, QWidget *parent)
{
	if (allowed) {
		return true;
	}
	/* Does not block: a hotkey may have asked for this during a service. */
	if (!notice) {
		auto *box = new QMessageBox(parent ? parent : OBSBasic::Get());
		box->setAttribute(Qt::WA_DeleteOnClose);
		box->setWindowModality(Qt::NonModal);
		box->setIcon(QMessageBox::Information);
		box->setWindowTitle(tr("Your plan"));
		box->setText(tr("%1: needs %2. You are using %3.").arg(what, plan == "Diamond" ? plan : tr("%1 or higher").arg(plan), PlanName()));
		QPushButton *go = nullptr;
		if (SignedIn()) {
			go = box->addButton(tr("See plans"), QMessageBox::AcceptRole);
		} else {
			box->setInformativeText(tr("Sign in to use your plan."));
			go = box->addButton(tr("Sign in"), QMessageBox::AcceptRole);
		}
		box->addButton(tr("Not now"), QMessageBox::RejectRole);
		connect(go, &QPushButton::clicked, this, [this] { SignedIn() ? OpenSite("/pricing") : SignIn(); });
		notice = box;
		box->show();
	}
	return false;
}

void Account::FillMenu(QMenu *menu)
{
	connect(menu, &QMenu::aboutToShow, this, [this, menu] {
		menu->clear();
		if (!SignedIn()) {
			menu->addAction(tr("LiveStudio Free"))->setEnabled(false);
			menu->addAction(tr("Sign in…"), this, &Account::SignIn);
			menu->addAction(tr("See plans"), this, [this] { OpenSite("/pricing"); });
			return;
		}
		menu->addAction(email)->setEnabled(false);
		QString state = tr("Free, no plan");
		if (tier != "None" && !ends) {
			/* Given by us, for as long as we like. */
			state = tr("%1, no end date").arg(tier);
		} else if (tier != "None") {
			state = tr("%1 until %2")
					.arg(tier, QLocale().toString(QDateTime::fromSecsSinceEpoch(ends).date(),
								      QLocale::ShortFormat));
		}
		if (QDateTime::currentSecsSinceEpoch() >= expires) {
			state = tr("Connect to the internet to check your plan");
		}
		menu->addAction(state)->setEnabled(false);
		menu->addSeparator();
		menu->addAction(tr("Refresh plan"), this, [this] { Refresh(true); });
		menu->addAction(tr("Manage account"), this, [this] { OpenSite("/account"); });
		menu->addSeparator();
		menu->addAction(tr("Sign out"), this, &Account::SignOut);
	});
}

void Account::OpenSite(const QString &path)
{
	siteOpened.start();
	QDesktopServices::openUrl(QUrl(kSite + path));
}

QNetworkReply *Account::Post(const QString &path, const QByteArray &body, int patience)
{
	QNetworkRequest request(QUrl(kSite + "/api/" + path));
	request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
	request.setTransferTimeout(patience);
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
	if (SignedIn()) {
		request.setRawHeader("Authorization", "Bearer " + secret.toLatin1());
	}
	QNetworkReply *reply = network->post(request, body);
	connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
	return reply;
}

QNetworkReply *Account::Fetch(const QString &path)
{
	QNetworkRequest request(QUrl(kSite + "/api/" + path));
	request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
	request.setRawHeader("Authorization", "Bearer " + secret.toLatin1());
	QNetworkReply *reply = network->get(request);
	connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
	return reply;
}

void Account::SignIn()
{
	if (dialog) {
		dialog->raise();
		dialog->activateWindow();
		return;
	}
	auto *box = new QDialog(OBSBasic::Get());
	box->setAttribute(Qt::WA_DeleteOnClose);
	box->setWindowTitle(tr("Sign in"));
	auto *layout = new QVBoxLayout(box);
	layout->setContentsMargins(24, 20, 24, 20);
	layout->setSpacing(12);
	auto *text = new QLabel(tr("Contacting the website…"));
	text->setWordWrap(true);
	text->setMinimumWidth(340);
	auto *code = new QLabel();
	code->setAlignment(Qt::AlignCenter);
	code->setTextInteractionFlags(Qt::TextSelectableByMouse);
	code->setProperty("class", "text-heading");
	code->setAccessibleName(tr("Sign-in code"));
	code->hide();
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
	auto *again = buttons->addButton(tr("Open the website again"), QDialogButtonBox::ActionRole);
	again->hide();
	layout->addWidget(text);
	layout->addWidget(code);
	layout->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::rejected, box, &QDialog::reject);
	connect(box, &QObject::destroyed, this, [this] {
		poll->stop();
		deviceCode.clear();
	});
	dialog = box;
	box->show();

	const QJsonObject body{{"name", QSysInfo::machineHostName()}};
	QNetworkReply *reply = Post("device/start", QJsonDocument(body).toJson(QJsonDocument::Compact));
	connect(reply, &QNetworkReply::finished, box, [this, reply, text, code, again] {
		const QJsonObject answer = QJsonDocument::fromJson(reply->readAll()).object();
		const QUrl url(answer["url"].toString());
		/* Only ever opens our own website. */
		if (answer["deviceCode"].toString().isEmpty() || url.host() != QUrl(kSite).host() ||
		    url.scheme() != QUrl(kSite).scheme()) {
			text->setText(tr("The website could not be reached. Check the internet connection and try again."));
			return;
		}
		deviceCode = answer["deviceCode"].toString();
		text->setText(tr("Your browser opens the LiveStudio website. Sign in there and approve this code:"));
		code->setText(answer["userCode"].toString());
		code->show();
		again->show();
		connect(again, &QPushButton::clicked, this, [url] { QDesktopServices::openUrl(url); });
		QDesktopServices::openUrl(url);
		poll->start(std::clamp(answer["interval"].toInt(3), 2, 30) * 1000);
	});
}

void Account::Poll()
{
	const QJsonObject body{{"deviceCode", deviceCode}};
	QNetworkReply *reply = Post("device/token", QJsonDocument(body).toJson(QJsonDocument::Compact));
	poll->stop();
	connect(reply, &QNetworkReply::finished, this, [this, reply] {
		if (!dialog || deviceCode.isEmpty()) {
			return;
		}
		const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		if (status == 200) {
			const QJsonObject answer = QJsonDocument::fromJson(reply->readAll()).object();
			const QByteArray license = answer["license"].toString().toLatin1();
			secret = answer["secret"].toString();
			if (!Accept(license)) {
				/* Do not use up one of the plan's computers. */
				Post("signout", "{}");
				Forget();
				dialog->close();
				QMessageBox::warning(OBSBasic::Get(), tr("Sign in"),
						     tr("The website's answer could not be verified. Check that this computer's "
							"date is right and that you have the latest version of LiveStudio."));
				return;
			}
			Store(license);
			refresh->start();
			dialog->close();
			emit Changed();
			QMessageBox::information(OBSBasic::Get(), tr("Sign in"),
						 tier == "None" ? tr("You are signed in as %1. You have no plan yet and use LiveStudio Free.").arg(email)
								: tr("You are signed in as %1 with %2.").arg(email, tier));
		} else if (status == 410) {
			dialog->close();
			QMessageBox::information(OBSBasic::Get(), tr("Sign in"), tr("The code has expired. Try again."));
		} else {
			/* Not approved yet, or a short break in the connection. */
			poll->start();
		}
	});
}

void Account::Refresh(bool tell)
{
	if (!SignedIn()) {
		return;
	}
	QNetworkReply *reply = Post("license", "{}");
	connect(reply, &QNetworkReply::finished, this, [this, reply, tell] {
		const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		QString message;
		if (status == 200) {
			const QByteArray license =
				QJsonDocument::fromJson(reply->readAll()).object()["license"].toString().toLatin1();
			if (Accept(license)) {
				Store(license);
				message = tier == "None" ? tr("You have no plan yet.") : tr("Your plan is %1.").arg(tier);
			} else {
				message = tr("The website's answer could not be verified.");
			}
		} else if (status == 401) {
			Forget();
			message = tr("This computer was signed out on the website.");
		} else {
			/* Offline: the last answer stays good until it expires. */
			message = tr("The website could not be reached. Your plan keeps working for now.");
		}
		emit Changed();
		if (tell) {
			QMessageBox::information(OBSBasic::Get(), tr("Your plan"), message);
		}
	});
}

void Account::SignOut()
{
	if (QMessageBox::question(OBSBasic::Get(), tr("Sign out"), tr("Sign out of LiveStudio on this computer?")) !=
	    QMessageBox::Yes) {
		return;
	}
	Post("signout", "{}");
	Forget();
	emit Changed();
}

void Account::Forget()
{
	refresh->stop();
	secret.clear();
	email.clear();
	tier.clear();
	ends = expires = 0;
	limits = kNoPlan;
	QFile::remove(FilePath());
}

bool Account::Accept(const QByteArray &license)
{
	const QByteArrayList parts = license.split('.');
	if (parts.size() != 2) {
		return false;
	}
	const auto options = QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors;
	const auto data = QByteArray::fromBase64Encoding(parts[0], options);
	const auto signature = QByteArray::fromBase64Encoding(parts[1], options);
	if (!data || !signature || !SignatureValid(*data, *signature)) {
		blog(LOG_WARNING, "[Live] The plan's signature is not valid");
		return false;
	}
	const QJsonObject plan = QJsonDocument::fromJson(*data).object();
	email = plan["user"].toString();
	tier = plan["tier"].toString();
	ends = plan["end"].toInteger();
	expires = plan["expires"].toInteger();
	limits = {plan["service"].toBool(),  plan["listen"].toBool(),   plan["nigerian"].toBool(),
		  plan["overlays"].toInt(1), plan["outputs"].toInt(0), plan["streams"].toInt(1)};
	return true;
}

void Account::Store(const QByteArray &license)
{
	QSaveFile file(FilePath());
	const QJsonObject saved{{"secret", secret}, {"license", QString::fromLatin1(license)}};
	if (!file.open(QIODevice::WriteOnly) ||
	    file.write(Seal(QJsonDocument(saved).toJson(QJsonDocument::Compact), false)) <= 0 || !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) || !file.commit()) {
		blog(LOG_WARNING, "[Live] The sign-in could not be saved");
	}
}

} // namespace Live
