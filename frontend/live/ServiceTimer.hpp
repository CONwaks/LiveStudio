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
#include <QString>

#include <functional>
#include <vector>

/* Countdown for the parts of a service. Qt Core only. */
namespace Live {

struct TimerPart {
	enum class End { CountOver, TimeUp, NextPart };

	QString name;
	int seconds = 300;
	/* The colour changes when this much is left. */
	int warning = 60;
	End end = End::CountOver;
	bool countUp = false;
	/* "HH:mm": count down to this time of day instead of a length. */
	QString until;
};

class ServiceTimer : public QObject {
	Q_OBJECT

public:
	enum class Phase { Idle, Normal, Warning, Over };

	explicit ServiceTimer(QObject *parent = nullptr);

	const std::vector<TimerPart> &Parts() const { return parts; }
	/* Keeps a running part going when it is still in the list. */
	void SetParts(const std::vector<TimerPart> &parts);

	int Current() const { return current; }
	bool Running() const { return running; }
	bool Started() const { return started; }
	Phase State() const;
	/* Seconds left, negative when over; seconds passed when counting up. */
	int Seconds() const;
	/* 0-1 */
	double Progress() const;
	QString Text() const;
	QString Name() const;

	void Start(int part);
	void Resume();
	void Pause();
	/* Back to the full length, stopped. */
	void Reset();
	void Next();
	void Previous();
	void AddSeconds(int seconds);
	/* Call a few times per second. */
	void Tick();

	/* "Worship 20", "Sermon - 45 min", "9:30 Announcements (5 minutes)",
	 * "Choir 1h 10m": one part per line. */
	static std::vector<TimerPart> ParseList(const QString &text);
	static QString Format(int seconds);

	/* Replaceable for tests. Milliseconds. */
	std::function<qint64()> clock;
	std::function<int()> secondOfDay;

signals:
	/* The text, colour or part changed. */
	void Changed();
	void Finished(int part);

private:
	std::vector<TimerPart> parts;
	QElapsedTimer elapsed;
	int current = 0;
	bool running = false;
	bool started = false;
	bool finished = false;
	qint64 length = 0; /* ms */
	qint64 passed = 0; /* ms before the last start */
	qint64 since = 0;
	QString lastShown;

	qint64 Passed() const;
	void Prepare(int part);
	void Notify();
};

} // namespace Live
