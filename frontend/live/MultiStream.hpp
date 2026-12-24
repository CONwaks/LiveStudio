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

#include <obs.hpp>

#include <QObject>
#include <QString>
#include <QWidget>

#include <memory>
#include <vector>

class QLabel;
class QTableWidget;
class QTimer;

namespace Live {

struct Destination {
	QString name;
	QString server;
	QString key;
	bool enabled = true;
	/* Given by MultiStream, for as long as the program runs. */
	int id = 0;
};

/* Sends the main stream to additional RTMP(S) services. The encoders of the
 * main stream are shared, so video is only ever encoded once. */
class MultiStream : public QObject {
	Q_OBJECT

public:
	explicit MultiStream(QObject *parent = nullptr);
	~MultiStream() override;

	const std::vector<Destination> &Destinations() const { return destinations; }
	/* While live, this starts and stops what was changed. */
	void SetDestinations(std::vector<Destination> next);

	/* Called once the main stream is live. */
	void Start(obs_output_t *mainOutput);
	void Stop();
	/* Drops the outputs, stopping them immediately if necessary. */
	void Release();

	QString Status(size_t index) const;

signals:
	void Changed();

private:
	struct Running {
		Destination destination;
		OBSServiceAutoRelease service;
		OBSOutputAutoRelease output;
		OBSSignal startSignal;
		OBSSignal stopSignal;
		OBSSignal reconnectSignal;
		QString error;
	};
	std::vector<Destination> destinations;
	std::vector<std::unique_ptr<Running>> running;
	/* The main stream, while it is live. */
	OBSWeakOutputAutoRelease main;
	int lastId = 0;

	void Number();
	void StartOne(const Destination &destination, obs_encoder_t *video, obs_encoder_t *audio);
	/* Starts all that should be live and are not. */
	void StartMissing();
	static void Drop(Running &item);
	void Load();
	void Save() const;
	static void OnStop(void *data, calldata_t *params);
	static void OnChange(void *data, calldata_t *params);
};

class MultiStreamPanel : public QWidget {
	Q_OBJECT

public:
	explicit MultiStreamPanel(MultiStream *streams, QWidget *parent = nullptr);

private:
	MultiStream *streams;
	QTableWidget *table;
	QTimer *timer;
	bool filling = false;

	void Fill();
	void UpdateStatus();
	void Edit(int row);
};

} // namespace Live
