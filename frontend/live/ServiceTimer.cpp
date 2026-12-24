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

#include "ServiceTimer.hpp"

#include <QRegularExpression>
#include <QStringList>
#include <QTime>

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "moc_ServiceTimer.cpp"

namespace Live {

ServiceTimer::ServiceTimer(QObject *parent) : QObject(parent)
{
	elapsed.start();
	clock = [this] {
		return elapsed.elapsed();
	};
	secondOfDay = [] {
		return QTime::currentTime().msecsSinceStartOfDay() / 1000;
	};
}

void ServiceTimer::SetParts(const std::vector<TimerPart> &next)
{
	const QString name = Name();
	const bool any = !parts.empty();
	parts = next;
	if (started && any) {
		/* Follow the part on air when the list is rearranged. */
		for (int i = 0; i < int(parts.size()); i++) {
			if (parts[i].name == name) {
				current = i;
				break;
			}
		}
	}
	current = std::clamp(current, 0, std::max(0, int(parts.size()) - 1));
	if (parts.empty()) {
		started = running = false;
	}
	if (!started && !parts.empty()) {
		Prepare(current);
	}
	Notify();
}

qint64 ServiceTimer::Passed() const
{
	return passed + (running ? clock() - since : 0);
}

int ServiceTimer::Seconds() const
{
	if (parts.empty()) {
		return 0;
	}
	if (parts[current].countUp) {
		return int(Passed() / 1000);
	}
	/* 0:01 stays up for the whole last second, then 0:00. */
	const qint64 left = length - Passed();
	return left >= 0 ? int((left + 999) / 1000) : -int(-left / 1000);
}

ServiceTimer::Phase ServiceTimer::State() const
{
	if (parts.empty() || !started) {
		return Phase::Idle;
	}
	const qint64 left = length - Passed();
	/* An open-ended count up has no end to warn about. */
	if (parts[current].countUp && length <= 0) {
		return Phase::Normal;
	}
	if (left <= 0) {
		return Phase::Over;
	}
	return left <= qint64(parts[current].warning) * 1000 ? Phase::Warning : Phase::Normal;
}

double ServiceTimer::Progress() const
{
	return length > 0 ? std::clamp(double(Passed()) / double(length), 0.0, 1.0) : 0.0;
}

QString ServiceTimer::Format(int seconds)
{
	const int value = std::abs(seconds);
	const QString sign = seconds < 0 ? "+" : "";
	if (value >= 3600) {
		return sign + QString("%1:%2:%3")
				      .arg(value / 3600)
				      .arg(value / 60 % 60, 2, 10, QChar('0'))
				      .arg(value % 60, 2, 10, QChar('0'));
	}
	return sign + QString("%1:%2").arg(value / 60).arg(value % 60, 2, 10, QChar('0'));
}

QString ServiceTimer::Text() const
{
	if (parts.empty()) {
		return "0:00";
	}
	if (State() == Phase::Over && parts[current].end == TimerPart::End::TimeUp && !parts[current].countUp) {
		return tr("Time up");
	}
	return Format(Seconds());
}

QString ServiceTimer::Name() const
{
	return parts.empty() ? QString() : parts[current].name;
}

void ServiceTimer::Prepare(int part)
{
	current = std::clamp(part, 0, std::max(0, int(parts.size()) - 1));
	passed = 0;
	finished = false;
	length = qint64(parts[current].seconds) * 1000;
	const QTime until = QTime::fromString(parts[current].until, "HH:mm");
	if (until.isValid()) {
		int left = until.msecsSinceStartOfDay() / 1000 - secondOfDay();
		/* Slightly past means late; much earlier means tomorrow. */
		if (left < -12 * 3600) {
			left += 24 * 3600;
		}
		length = qint64(std::max(0, left)) * 1000;
	}
}

void ServiceTimer::Start(int part)
{
	if (part < 0 || part >= int(parts.size())) {
		return;
	}
	Prepare(part);
	since = clock();
	started = running = true;
	Notify();
}

void ServiceTimer::Resume()
{
	if (parts.empty() || running) {
		return;
	}
	if (!started) {
		Start(current);
		return;
	}
	since = clock();
	running = true;
	Notify();
}

void ServiceTimer::Pause()
{
	if (!running) {
		return;
	}
	passed = Passed();
	running = false;
	Notify();
}

void ServiceTimer::Reset()
{
	running = started = false;
	if (!parts.empty()) {
		Prepare(current);
	}
	Notify();
}

void ServiceTimer::Next()
{
	if (current + 1 < int(parts.size())) {
		Start(current + 1);
	}
}

void ServiceTimer::Previous()
{
	if (current > 0) {
		Start(current - 1);
	}
}

void ServiceTimer::AddSeconds(int seconds)
{
	if (parts.empty()) {
		return;
	}
	length = std::max<qint64>(0, length + qint64(seconds) * 1000);
	/* Time added after the end: it may run out a second time. */
	if (length > Passed()) {
		finished = false;
	}
	Notify();
}

void ServiceTimer::Tick()
{
	if (running && !finished && State() == Phase::Over) {
		finished = true;
		emit Finished(current);
		if (parts[current].end == TimerPart::End::NextPart && current + 1 < int(parts.size())) {
			Start(current + 1);
			return;
		}
	}
	const QString shown = Text() + QChar('0' + int(State()));
	if (shown != lastShown) {
		Notify();
	}
}

void ServiceTimer::Notify()
{
	lastShown = Text() + QChar('0' + int(State()));
	emit Changed();
}

std::vector<TimerPart> ServiceTimer::ParseList(const QString &text)
{
	static const auto options = QRegularExpression::CaseInsensitiveOption;
	static const QRegularExpression startTime("^\\s*\\d{1,2}[:.]\\d{2}\\s*(?:am|pm)?\\s*(?:[-–—]\\s*\\d{1,2}[:.]\\d{2}\\s*"
						  "(?:am|pm)?)?\\s*[-–—:.)]?\\s+(?=\\D)",
						  options);
	static const QRegularExpression bullet("^\\s*(?:[-•*]|\\d{1,2}[.)])\\s+");
	static const QRegularExpression hours("(\\d+)\\s*(?:hours?|hrs?|h)\\b(?:\\s*(\\d+)\\s*(?:minutes?|mins?|m)?\\b)?", options);
	static const QRegularExpression minutes("(\\d+)\\s*(?:minutes?|mins?|m|')(?:\\b|$|(?=\\W))", options);
	static const QRegularExpression seconds("(\\d+)\\s*(?:seconds?|secs?|s)\\b", options);
	static const QRegularExpression colon("(\\d{1,3}):(\\d{2})\\s*\\)?\\s*$");
	static const QRegularExpression plain("[\\s,:(–—-](\\d{1,3})\\s*\\)?\\s*$");

	std::vector<TimerPart> result;
	for (QString line : text.split('\n')) {
		line = line.simplified();
		line.remove(bullet);
		QString rest = line;
		rest.remove(startTime);
		int total = 0;
		QRegularExpressionMatch match;
		if ((match = hours.match(rest)).hasMatch()) {
			total = match.captured(1).toInt() * 3600 + match.captured(2).toInt() * 60;
			rest.remove(match.capturedStart(), match.capturedLength());
		} else if ((match = minutes.match(rest)).hasMatch()) {
			total = match.captured(1).toInt() * 60;
			rest.remove(match.capturedStart(), match.capturedLength());
			if ((match = seconds.match(rest)).hasMatch()) {
				total += match.captured(1).toInt();
				rest.remove(match.capturedStart(), match.capturedLength());
			}
		} else if ((match = seconds.match(rest)).hasMatch()) {
			total = match.captured(1).toInt();
			rest.remove(match.capturedStart(), match.capturedLength());
		} else if ((match = colon.match(rest)).hasMatch()) {
			total = match.captured(1).toInt() * 60 + match.captured(2).toInt();
			rest.truncate(match.capturedStart());
		} else if ((match = plain.match(rest)).hasMatch()) {
			total = match.captured(1).toInt() * 60;
			rest.truncate(match.capturedStart());
		}
		static const QRegularExpression edges("^[\\s\\-–—:,.()]+|[\\s\\-–—:,.()]+$");
		rest.remove(edges);
		if (rest.isEmpty() || !rest.contains(QRegularExpression("\\p{L}"))) {
			continue;
		}
		TimerPart part;
		part.name = rest;
		part.seconds = total > 0 ? std::min(total, 24 * 3600) : 300;
		part.warning = std::min(60, part.seconds / 5);
		result.push_back(part);
	}
	return result;
}

} // namespace Live
