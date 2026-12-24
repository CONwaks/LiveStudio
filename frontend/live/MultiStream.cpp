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

#include "MultiStream.hpp"
#include "Account.hpp"
#include "Widgets.hpp"

#include <OBSApp.hpp>
#include <qt-wrappers.hpp>

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dpapi.h>
#endif

#include "moc_MultiStream.cpp"

namespace Live {

static constexpr const char *kConfigPath = "live-studio/destinations.json";

/* Stream keys are credentials: keep them encrypted for the current Windows
 * user instead of writing them to disk in plain text. */
static QString Protect(const QString &text)
{
#ifdef _WIN32
	QByteArray plain = text.toUtf8();
	DATA_BLOB in{DWORD(plain.size()), reinterpret_cast<BYTE *>(plain.data())};
	DATA_BLOB out{};
	if (plain.isEmpty() || !CryptProtectData(&in, L"Stream key", nullptr, nullptr, nullptr,
						 CRYPTPROTECT_UI_FORBIDDEN, &out)) {
		return QString();
	}
	QByteArray result(reinterpret_cast<char *>(out.pbData), int(out.cbData));
	LocalFree(out.pbData);
	return QString::fromLatin1(result.toBase64());
#else
	return QString::fromLatin1(text.toUtf8().toBase64());
#endif
}

static QString Unprotect(const char *stored)
{
	QByteArray data = QByteArray::fromBase64(QByteArray(stored));
#ifdef _WIN32
	DATA_BLOB in{DWORD(data.size()), reinterpret_cast<BYTE *>(data.data())};
	DATA_BLOB out{};
	if (data.isEmpty() ||
	    !CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) {
		return QString();
	}
	QString result = QString::fromUtf8(reinterpret_cast<char *>(out.pbData), int(out.cbData));
	SecureZeroMemory(out.pbData, out.cbData);
	LocalFree(out.pbData);
	return result;
#else
	return QString::fromUtf8(data);
#endif
}

MultiStream::MultiStream(QObject *parent) : QObject(parent)
{
	Load();
}

MultiStream::~MultiStream()
{
	Release();
}

void MultiStream::SetDestinations(std::vector<Destination> next)
{
	destinations = std::move(next);
	Number();
	Save();
	if (main) {
		/* The others are not touched. */
		auto gone = std::remove_if(running.begin(), running.end(), [this](const std::unique_ptr<Running> &item) {
			const Destination &old = item->destination;
			for (const Destination &now : destinations) {
				if (now.id == old.id && now.enabled && now.server == old.server && now.key == old.key) {
					return false;
				}
			}
			blog(LOG_INFO, "[Live] Destination '%s' taken off", QT_TO_UTF8(old.name));
			Drop(*item);
			return true;
		});
		running.erase(gone, running.end());
		StartMissing();
	}
	emit Changed();
}

void MultiStream::Number()
{
	for (Destination &destination : destinations) {
		if (!destination.id) {
			destination.id = ++lastId;
		}
	}
}

void MultiStream::Start(obs_output_t *mainOutput)
{
	Release();
	main = mainOutput ? obs_output_get_weak_output(mainOutput) : nullptr;
	StartMissing();
	emit Changed();
}

void MultiStream::StartMissing()
{
	OBSOutputAutoRelease output = obs_weak_output_get_output(main);
	obs_encoder_t *video = output ? obs_output_get_video_encoder(output) : nullptr;
	obs_encoder_t *audio = output ? obs_output_get_audio_encoder(output, 0) : nullptr;
	if (!video || !audio) {
		blog(LOG_WARNING, "[Live] Main stream has no encoders to share");
		return;
	}
	for (const Destination &destination : destinations) {
		const bool there = std::any_of(running.begin(), running.end(), [&destination](const auto &item) {
			return item->destination.id == destination.id;
		});
		if (!there && destination.enabled && !destination.server.isEmpty()) {
			StartOne(destination, video, audio);
		}
	}
}

void MultiStream::StartOne(const Destination &destination, obs_encoder_t *video, obs_encoder_t *audio)
{
	auto item = std::make_unique<Running>();
	item->destination = destination;
	/* The main stream counts as one. */
	const auto used = std::count_if(running.begin(), running.end(), [](const auto &other) -> bool { return other->output; });
	if (int(used) + 1 >= Account::Get().Allowed().streams) {
		item->error = tr("Your plan streams to %n platform(s)", nullptr, Account::Get().Allowed().streams);
		running.push_back(std::move(item));
		return;
	}
	std::string name = "live_multistream_" + std::to_string(destination.id);

	OBSDataAutoRelease serviceSettings = obs_data_create();
	obs_data_set_string(serviceSettings, "server", QT_TO_UTF8(destination.server));
	obs_data_set_string(serviceSettings, "key", QT_TO_UTF8(destination.key));
	item->service = obs_service_create("rtmp_custom", name.c_str(), serviceSettings, nullptr);

	OBSDataAutoRelease settings = obs_data_create();
	/* Ride out longer network hiccups before dropping frames. The
	 * encoder is shared, so one slow service must never be allowed
	 * to lower the bitrate of the others. */
	obs_data_set_int(settings, "drop_threshold_ms", 2000);
	obs_data_set_int(settings, "pframe_drop_threshold_ms", 2500);
	obs_data_set_bool(settings, "dyn_bitrate", false);
	item->output = obs_output_create("rtmp_output", name.c_str(), settings, nullptr);
	if (!item->service || !item->output) {
		item->error = tr("Could not be created");
		running.push_back(std::move(item));
		return;
	}

	obs_output_set_video_encoder(item->output, video);
	obs_output_set_audio_encoder(item->output, audio, 0);
	obs_output_set_service(item->output, item->service);
	obs_output_set_reconnect_settings(item->output, 25, 2);

	signal_handler_t *signals_ = obs_output_get_signal_handler(item->output);
	item->startSignal.Connect(signals_, "start", OnChange, this);
	item->reconnectSignal.Connect(signals_, "reconnect", OnChange, this);
	item->stopSignal.Connect(signals_, "stop", OnStop, this);

	if (!obs_output_start(item->output)) {
		const char *error = obs_output_get_last_error(item->output);
		item->error = error ? QT_UTF8(error) : tr("Could not start");
		blog(LOG_WARNING, "[Live] Destination '%s' failed to start", QT_TO_UTF8(destination.name));
	} else {
		blog(LOG_INFO, "[Live] Destination '%s' starting", QT_TO_UTF8(destination.name));
	}
	running.push_back(std::move(item));
}

void MultiStream::Stop()
{
	main = nullptr;
	for (auto &item : running) {
		if (item->output && obs_output_active(item->output)) {
			obs_output_stop(item->output);
		}
	}
	emit Changed();
}

void MultiStream::Drop(Running &item)
{
	item.startSignal.Disconnect();
	item.stopSignal.Disconnect();
	item.reconnectSignal.Disconnect();
	if (item.output && obs_output_active(item.output)) {
		obs_output_force_stop(item.output);
	}
}

void MultiStream::Release()
{
	main = nullptr;
	for (auto &item : running) {
		Drop(*item);
	}
	running.clear();
}

void MultiStream::OnChange(void *data, calldata_t *)
{
	auto *self = static_cast<MultiStream *>(data);
	QMetaObject::invokeMethod(self, &MultiStream::Changed, Qt::QueuedConnection);
}

void MultiStream::OnStop(void *data, calldata_t *params)
{
	auto *self = static_cast<MultiStream *>(data);
	auto *output = static_cast<obs_output_t *>(calldata_ptr(params, "output"));
	long long code = calldata_int(params, "code");
	const char *last = calldata_string(params, "last_error");
	QString error;
	if (code != OBS_OUTPUT_SUCCESS) {
		switch (code) {
		case OBS_OUTPUT_BAD_PATH:
			error = tr("The server address is not right");
			break;
		case OBS_OUTPUT_CONNECT_FAILED:
			error = tr("Could not reach the server");
			break;
		case OBS_OUTPUT_INVALID_STREAM:
			error = tr("Stream key was rejected");
			break;
		case OBS_OUTPUT_DISCONNECTED:
			error = tr("The connection was lost");
			break;
		default:
			error = last && *last ? QT_UTF8(last) : tr("Connection failed (%1)").arg(code);
		}
	}
	QMetaObject::invokeMethod(
		self,
		[self, output, error] {
			for (auto &item : self->running) {
				if (item->output == output) {
					item->error = error;
				}
			}
			emit self->Changed();
		},
		Qt::QueuedConnection);
}

QString MultiStream::Status(size_t index) const
{
	for (const auto &item : running) {
		if (item->destination.id != destinations[index].id) {
			continue;
		}
		if (!item->error.isEmpty()) {
			return item->error;
		}
		if (!item->output) {
			break;
		}
		if (obs_output_reconnecting(item->output)) {
			return tr("Reconnecting…");
		}
		if (obs_output_active(item->output)) {
			int total = obs_output_get_total_frames(item->output);
			int dropped = obs_output_get_frames_dropped(item->output);
			double percent = total ? 100.0 * dropped / total : 0.0;
			return tr("Live, %1% dropped").arg(percent, 0, 'f', 1);
		}
		return tr("Stopped");
	}
	return destinations[index].enabled ? tr("Ready") : tr("Off");
}

void MultiStream::Load()
{
	BPtr<char> path = GetAppConfigPathPtr(kConfigPath);
	OBSDataAutoRelease root = obs_data_create_from_json_file_safe(path, "bak");
	OBSDataArrayAutoRelease items = root ? obs_data_get_array(root, "destinations") : nullptr;
	for (size_t i = 0; items && i < obs_data_array_count(items); i++) {
		OBSDataAutoRelease item = obs_data_array_item(items, i);
		destinations.push_back({QT_UTF8(obs_data_get_string(item, "name")),
					QT_UTF8(obs_data_get_string(item, "server")),
					Unprotect(obs_data_get_string(item, "protected_key")),
					obs_data_get_bool(item, "enabled")});
	}
	Number();
}

void MultiStream::Save() const
{
	OBSDataAutoRelease root = obs_data_create();
	OBSDataArrayAutoRelease items = obs_data_array_create();
	for (const Destination &destination : destinations) {
		OBSDataAutoRelease item = obs_data_create();
		obs_data_set_string(item, "name", QT_TO_UTF8(destination.name));
		obs_data_set_string(item, "server", QT_TO_UTF8(destination.server));
		obs_data_set_string(item, "protected_key", QT_TO_UTF8(Protect(destination.key)));
		obs_data_set_bool(item, "enabled", destination.enabled);
		obs_data_array_push_back(items, item);
	}
	obs_data_set_array(root, "destinations", items);
	BPtr<char> path = GetAppConfigPathPtr(kConfigPath);
	obs_data_save_json_safe(root, path, "tmp", "bak");
#ifndef _WIN32
	/* Not encrypted here, so at least nobody else on this computer can read it. */
	for (const QString &file : {QT_UTF8(path), QT_UTF8(path) + ".bak"}) {
		QFile::setPermissions(file, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
	}
#endif
}

/* ------------------------------------------------------------------------- */

struct Preset {
	const char *name;
	const char *server;
};
static const Preset kPresets[] = {
	{"YouTube", "rtmps://a.rtmps.youtube.com:443/live2"},
	{"Facebook Live", "rtmps://live-api-s.facebook.com:443/rtmp/"},
	{"Twitch", "rtmp://live.twitch.tv/app"},
	{"Custom", ""},
};

MultiStreamPanel::MultiStreamPanel(MultiStream *streams_, QWidget *parent) : QWidget(parent), streams(streams_)
{
	auto *layout = new QVBoxLayout(this);
	auto *hint = new QLabel(tr("These go live together with the main stream and share its encoder. While you are live, tick one to start it and untick it to stop it."));
	hint->setWordWrap(true);
	layout->addWidget(hint);

	table = new QTableWidget(0, 2);
	table->setHorizontalHeaderLabels({tr("Destination"), tr("Status")});
	table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
	table->verticalHeader()->hide();
	table->setObjectName("liveTable");
	table->setShowGrid(false);
	table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
	table->horizontalHeader()->setHighlightSections(false);
	table->setSelectionBehavior(QAbstractItemView::SelectRows);
	table->setSelectionMode(QAbstractItemView::SingleSelection);
	table->setEditTriggers(QAbstractItemView::NoEditTriggers);
	layout->addWidget(table);

	auto *buttons = new QHBoxLayout();
	auto *add = new QPushButton(tr("Add"));
	auto *edit = new QPushButton(tr("Edit"));
	auto *remove = new QPushButton(tr("Remove"));
	for (QPushButton *button : {add, edit, remove}) {
		buttons->addWidget(button);
	}
	layout->addLayout(buttons);

	connect(add, &QPushButton::clicked, this, [this] { Edit(-1); });
	connect(edit, &QPushButton::clicked, this, [this] {
		if (table->currentRow() >= 0) {
			Edit(table->currentRow());
		}
	});
	connect(table, &QTableWidget::cellDoubleClicked, this, [this](int row, int) { Edit(row); });
	connect(remove, &QPushButton::clicked, this, [this] {
		int row = table->currentRow();
		if (row < 0) {
			return;
		}
		auto next = streams->Destinations();
		if (QMessageBox::question(this, tr("Remove destination"),
					  tr("Remove \"%1\" and its saved stream key?").arg(next[row].name)) !=
		    QMessageBox::Yes) {
			return;
		}
		next.erase(next.begin() + row);
		streams->SetDestinations(std::move(next));
		Fill();
	});
	connect(table, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {
		if (filling || item->column() != 0) {
			return;
		}
		auto next = streams->Destinations();
		next[item->row()].enabled = item->checkState() == Qt::Checked;
		streams->SetDestinations(std::move(next));
	});
	connect(streams, &MultiStream::Changed, this, &MultiStreamPanel::UpdateStatus);

	timer = new QTimer(this);
	connect(timer, &QTimer::timeout, this, &MultiStreamPanel::UpdateStatus);
	timer->start(2000);
	Fill();
}

void MultiStreamPanel::Fill()
{
	filling = true;
	const auto &items = streams->Destinations();
	table->setRowCount(int(items.size()));
	for (int row = 0; row < int(items.size()); row++) {
		auto *name = new QTableWidgetItem(items[row].name);
		name->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
		name->setCheckState(items[row].enabled ? Qt::Checked : Qt::Unchecked);
		table->setItem(row, 0, name);
		table->setItem(row, 1, new QTableWidgetItem());
	}
	filling = false;
	UpdateStatus();
}

void MultiStreamPanel::UpdateStatus()
{
	if (table->rowCount() != int(streams->Destinations().size())) {
		return;
	}
	for (int row = 0; row < table->rowCount(); row++) {
		QString status = streams->Status(row);
		table->item(row, 1)->setText(status);
		table->item(row, 1)->setToolTip(status);
	}
}

void MultiStreamPanel::Edit(int row)
{
	auto next = streams->Destinations();
	Destination value = row >= 0 ? next[row] : Destination{};

	QDialog dialog(this);
	dialog.setWindowTitle(row >= 0 ? tr("Edit destination") : tr("Add destination"));
	dialog.setMinimumWidth(460);
	auto *form = new QFormLayout(&dialog);
	auto *service = new QComboBox();
	for (const Preset &preset : kPresets) {
		service->addItem(preset.name, preset.server);
	}
	auto *name = new QLineEdit(value.name);
	auto *server = new QLineEdit(value.server);
	auto *key = new QLineEdit(value.key);
	key->setEchoMode(QLineEdit::Password);
	form->addRow(tr("Service"), service);
	form->addRow(tr("Name"), name);
	form->addRow(tr("Server"), server);
	form->addRow(tr("Stream key"), key);

	auto apply = [=](int index) {
		if (index < service->count() - 1) {
			name->setText(service->itemText(index));
			server->setText(service->itemData(index).toString());
		}
	};
	if (row >= 0) {
		int match = service->findData(value.server);
		service->setCurrentIndex(match >= 0 ? match : service->count() - 1);
	} else {
		apply(0);
	}
	connect(service, &QComboBox::currentIndexChanged, &dialog, apply);

	auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	form->addRow(box);
	connect(box, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	connect(box, &QDialogButtonBox::accepted, &dialog, [&] {
		QString url = server->text().trimmed();
		if (!url.startsWith("rtmp://") && !url.startsWith("rtmps://")) {
			QMessageBox::warning(&dialog, tr("Server"),
					     tr("The server must start with rtmp:// or rtmps://"));
			return;
		}
		dialog.accept();
	});
	AlignForms(&dialog);
	if (dialog.exec() != QDialog::Accepted) {
		return;
	}

	value.name = name->text().trimmed().isEmpty() ? service->currentText() : name->text().trimmed();
	value.server = server->text().trimmed();
	value.key = key->text().trimmed();
	if (row >= 0) {
		next[row] = value;
	} else {
		next.push_back(value);
	}
	streams->SetDestinations(std::move(next));
	Fill();
}

} // namespace Live
