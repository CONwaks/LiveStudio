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

#include "TimerStage.hpp"
#include "PaintedSource.hpp"

#include <OBSApp.hpp>
#include <qt-wrappers.hpp>

#include <QEasingCurve>
#include <QFontMetricsF>
#include <QPainter>
#include <QTimer>
#include <QVariantAnimation>

#include <algorithm>

#include "moc_TimerStage.cpp"

namespace Live {

static constexpr const char *kConfigPath = "live-studio/timer.json";

TimerStage &TimerStage::Get()
{
	/* Owns timers, so it has to go before the application does. */
	static TimerStage *stage = [] {
		auto *created = new TimerStage();
		created->setParent(qApp);
		return created;
	}();
	return *stage;
}

TimerStage::TimerStage() : timer(new ServiceTimer(this)), glide(new QVariantAnimation(this))
{
	glide->setDuration(450);
	glide->setEasingCurve(QEasingCurve::InOutCubic);
	connect(glide, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
		position = value.toDouble();
		emit Changed();
	});
	connect(timer, &ServiceTimer::Changed, this, &TimerStage::Changed);
	auto *tick = new QTimer(this);
	connect(tick, &QTimer::timeout, timer, &ServiceTimer::Tick);
	tick->start(100);
	Load();
}

void TimerStage::SetLook(const TimerLook &next)
{
	look = next;
	const bool wanted = compact;
	compact = !compact;
	SetCompact(wanted);
	Save();
	emit Changed();
}

void TimerStage::SetParts(const std::vector<TimerPart> &parts)
{
	timer->SetParts(parts);
	Save();
}

void TimerStage::SetCompact(bool next)
{
	if (next == compact) {
		return;
	}
	compact = next;
	glide->stop();
	glide->setStartValue(position);
	glide->setEndValue(compact && look.glide ? 1.0 : 0.0);
	glide->start();
}

void TimerStage::SetMessage(const QString &next)
{
	message = next.trimmed();
	emit Changed();
}

static QRectF Between(const QRectF &a, const QRectF &b, double t)
{
	auto mix = [t](double x, double y) {
		return x + (y - x) * t;
	};
	return {mix(a.x(), b.x()), mix(a.y(), b.y()), mix(a.width(), b.width()), mix(a.height(), b.height())};
}

/* Largest size up to `height` at which the text fits the width. */
static QFont FitFont(const QString &family, const QString &text, double height, double width)
{
	QFont font(family);
	font.setPixelSize(std::max(1, int(height)));
	const double needed = QFontMetricsF(font).horizontalAdvance(text);
	if (needed > width && needed > 0) {
		font.setPixelSize(std::max(1, int(height * width / needed)));
	}
	return font;
}

QImage TimerStage::Render(const QString &place, const QSize &size) const
{
	QImage image(size, QImage::Format_RGBA8888_Premultiplied);
	image.fill(Qt::transparent);
	if (!timer->Started()) {
		return image;
	}
	const double t = place == "full" ? 0.0 : place == "corner" ? 1.0 : position;
	const double width = size.width(), height = size.height();
	QPainter painter(&image);
	painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);

	const QRectF full(0, 0, width, height);
	const double margin = height * 0.035;
	QRectF corner(0, 0, width * 0.2, height * 0.15);
	corner.moveLeft(look.corner % 2 ? width - corner.width() - margin : margin);
	corner.moveTop(look.corner < 2 ? margin : height - corner.height() - margin);
	const QRectF panel = Between(full, corner, t);

	/* In the corner the panel stays readable over any picture. */
	if (!look.transparent || t > 0.0) {
		QColor fill = look.background;
		if (look.transparent) {
			fill.setAlphaF(float(0.82 * t));
		} else {
			fill.setAlphaF(float(1.0 - 0.14 * t));
		}
		painter.setPen(Qt::NoPen);
		painter.setBrush(fill);
		const double radius = height * 0.018 * t;
		painter.drawRoundedRect(panel, radius, radius);
	}

	const ServiceTimer::Phase phase = timer->State();
	const QColor color = phase == ServiceTimer::Phase::Over      ? look.over
			     : phase == ServiceTimer::Phase::Warning ? look.warning
								     : look.normal;
	const QRectF inner = panel.adjusted(panel.width() * 0.06, panel.height() * 0.08, -panel.width() * 0.06,
					    -panel.height() * 0.08);
	const double digits = (look.size * (1.0 - t) + 0.56 * t) * panel.height();
	const double label = std::min(digits * 0.32, inner.height() * 0.22);
	const bool named = look.showName && !timer->Name().isEmpty();
	const bool noted = !message.isEmpty() && t < 0.5;
	const double total = digits + (named ? label * 1.35 : 0) + (noted ? label * 1.8 : 0);
	double y = inner.center().y() - total / 2;

	auto draw = [&](const QString &text, double textHeight, const QColor &ink, bool fixedWidth) {
		/* Sized for the widest digits so the text does not jump. */
		QString widest = text;
		if (fixedWidth) {
			for (QChar &c : widest) {
				c = c.isDigit() ? QChar('0') : c;
			}
		}
		const QFont font = FitFont(look.font, widest, textHeight * 0.92, inner.width());
		const QRectF box(inner.left(), y, inner.width(), textHeight);
		painter.setFont(font);
		if (look.transparent && t < 1.0) {
			const double offset = std::max(1.0, height * 0.003);
			painter.setPen(QColor(0, 0, 0, 170));
			painter.drawText(box.translated(offset, offset), Qt::AlignCenter, text);
		}
		painter.setPen(ink);
		painter.drawText(box, Qt::AlignCenter, text);
		y += textHeight;
	};
	if (named) {
		QColor soft = look.normal;
		soft.setAlphaF(0.8f);
		draw(timer->Name(), label, soft, false);
		y += label * 0.35;
	}
	draw(timer->Text(), digits, color, true);
	if (noted) {
		y += label * 0.8;
		draw(message, label, look.warning, false);
	}

	if (look.showBar && timer->Progress() > 0.0) {
		const double thick = std::max(2.0, height * (0.012 - 0.006 * t));
		QRectF bar(inner.left(), panel.bottom() - thick * 2.5, inner.width(), thick);
		QColor track = look.normal;
		track.setAlphaF(0.18f);
		painter.setPen(Qt::NoPen);
		painter.setBrush(track);
		painter.drawRoundedRect(bar, thick / 2, thick / 2);
		bar.setWidth(std::max(thick, bar.width() * (1.0 - timer->Progress())));
		painter.setBrush(color);
		painter.drawRoundedRect(bar, thick / 2, thick / 2);
	}
	return image;
}

/* ------------------------------------------------------------------------- */

void TimerStage::Load()
{
	std::vector<TimerPart> parts;
	BPtr<char> path = GetAppConfigPathPtr(kConfigPath);
	OBSDataAutoRelease root = obs_data_create_from_json_file_safe(path, "bak");
	if (root) {
		OBSDataArrayAutoRelease items = obs_data_get_array(root, "parts");
		for (size_t i = 0; i < obs_data_array_count(items); i++) {
			OBSDataAutoRelease item = obs_data_array_item(items, i);
			TimerPart part;
			part.name = QT_UTF8(obs_data_get_string(item, "name"));
			part.seconds = std::clamp(int(obs_data_get_int(item, "seconds")), 0, 24 * 3600);
			part.warning = std::clamp(int(obs_data_get_int(item, "warning")), 0, 24 * 3600);
			part.end = TimerPart::End(std::clamp(int(obs_data_get_int(item, "end")), 0, 2));
			part.countUp = obs_data_get_bool(item, "count_up");
			part.until = QT_UTF8(obs_data_get_string(item, "until"));
			parts.push_back(part);
		}
		OBSDataAutoRelease saved = obs_data_get_obj(root, "look");
		if (saved) {
			auto color = [&](const char *key, QColor &value) {
				QColor read = QColor::fromString(QLatin1String(obs_data_get_string(saved, key)));
				value = read.isValid() ? read : value;
			};
			look.font = QT_UTF8(obs_data_get_string(saved, "font"));
			color("normal", look.normal);
			color("warning", look.warning);
			color("over", look.over);
			color("background", look.background);
			look.transparent = obs_data_get_bool(saved, "transparent");
			look.showName = obs_data_get_bool(saved, "show_name");
			look.showBar = obs_data_get_bool(saved, "show_bar");
			look.glide = obs_data_get_bool(saved, "glide");
			look.corner = std::clamp(int(obs_data_get_int(saved, "corner")), 0, 3);
			look.size = std::clamp(obs_data_get_double(saved, "size"), 0.1, 0.6);
		}
	} else {
		auto part = [&](const QString &name, int minutes) {
			TimerPart entry;
			entry.name = name;
			entry.seconds = minutes * 60;
			parts.push_back(entry);
		};
		part(tr("Worship"), 25);
		part(tr("Announcements"), 5);
		part(tr("Sermon"), 40);
	}
	timer->SetParts(parts);
}

void TimerStage::Save() const
{
	OBSDataAutoRelease root = obs_data_create();
	OBSDataArrayAutoRelease items = obs_data_array_create();
	for (const TimerPart &part : timer->Parts()) {
		OBSDataAutoRelease item = obs_data_create();
		obs_data_set_string(item, "name", QT_TO_UTF8(part.name));
		obs_data_set_int(item, "seconds", part.seconds);
		obs_data_set_int(item, "warning", part.warning);
		obs_data_set_int(item, "end", int(part.end));
		obs_data_set_bool(item, "count_up", part.countUp);
		obs_data_set_string(item, "until", QT_TO_UTF8(part.until));
		obs_data_array_push_back(items, item);
	}
	OBSDataAutoRelease saved = obs_data_create();
	auto color = [&](const char *key, const QColor &value) {
		obs_data_set_string(saved, key, QT_TO_UTF8(value.name(QColor::HexArgb)));
	};
	obs_data_set_string(saved, "font", QT_TO_UTF8(look.font));
	color("normal", look.normal);
	color("warning", look.warning);
	color("over", look.over);
	color("background", look.background);
	obs_data_set_bool(saved, "transparent", look.transparent);
	obs_data_set_bool(saved, "show_name", look.showName);
	obs_data_set_bool(saved, "show_bar", look.showBar);
	obs_data_set_bool(saved, "glide", look.glide);
	obs_data_set_int(saved, "corner", look.corner);
	obs_data_set_double(saved, "size", look.size);
	obs_data_set_array(root, "parts", items);
	obs_data_set_obj(root, "look", saved);
	BPtr<char> path = GetAppConfigPathPtr(kConfigPath);
	obs_data_save_json_safe(root, path, "tmp", "bak");
}

void RegisterTimerSource()
{
	static obs_source_info info = {};
	SetupPaintedSource(info);
	info.id = kTimerSourceId;
	info.get_name = [](void *) {
		return "Live Timer";
	};
	info.create = [](obs_data_t *settings, obs_source_t *) -> void * {
		return new PaintedSource(settings, &TimerStage::Get(), [](const QString &place, const QSize &size) {
			return TimerStage::Get().Render(place, size);
		});
	};
	info.get_properties = [](void *) {
		obs_properties_t *properties = obs_properties_create();
		obs_property_t *list = obs_properties_add_list(properties, "theme", "Position", OBS_COMBO_TYPE_LIST,
							       OBS_COMBO_FORMAT_STRING);
		obs_property_list_add_string(list, "Large, moves to the corner", "");
		obs_property_list_add_string(list, "Always large", "full");
		obs_property_list_add_string(list, "Always in the corner", "corner");
		return properties;
	};
	obs_register_source(&info);
}

} // namespace Live
