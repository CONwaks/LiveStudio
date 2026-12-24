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

#include "AlertStage.hpp"

#include <obs.hpp>
#include <OBSApp.hpp>
#include <qt-wrappers.hpp>
#include <util/platform.h>

#include <QApplication>
#include <QFontMetricsF>
#include <QPainter>
#include <QTimer>

#include <algorithm>
#include <cmath>
#include <mutex>

#include "moc_AlertStage.cpp"

namespace Live {

static constexpr const char *kConfigPath = "live-studio/alerts.json";
static constexpr int kPiece = 4096;

AlertStage &AlertStage::Get()
{
	static AlertStage *stage = [] {
		auto *created = new AlertStage();
		created->setParent(qApp);
		return created;
	}();
	return *stage;
}

AlertStage::AlertStage() : end(new QTimer(this))
{
	end->setSingleShot(true);
	connect(end, &QTimer::timeout, this, [this] {
		Stop();
		emit Finished();
	});
	Load();
}

void AlertStage::Start(const Alert &alert)
{
	current = alert;
	/* Several lines run on as one. */
	QStringList lines = alert.text.split('\n', Qt::SkipEmptyParts);
	for (QString &line : lines) {
		line = line.simplified();
	}
	lines.removeAll(QString());
	current.text = lines.join("     •     ");
	running = !current.text.isEmpty();
	started = os_gettime_ns();
	Schedule();
	emit Changed();
}

void AlertStage::Stop()
{
	end->stop();
	if (running) {
		running = false;
		emit Changed();
	}
}

void AlertStage::Schedule()
{
	end->stop();
	if (!running) {
		return;
	}
	double seconds = look.scroll ? 0.0 : look.seconds;
	if (look.scroll && look.passes > 0) {
		/* The same for every size of picture. */
		const auto picture = Paint(current, QSize(1920, 1080));
		seconds = look.passes * (1920 - picture->left + picture->wordsWidth) / picture->speed;
	}
	if (seconds > 0) {
		const double gone = double(os_gettime_ns() - started) / 1e9;
		end->start(int(std::max(0.05, seconds - gone) * 1000));
	}
}

void AlertStage::SetLook(const AlertLook &next)
{
	look = next;
	Save();
	Schedule();
	emit Changed();
}

void AlertStage::SetSaved(const std::vector<Alert> &alerts)
{
	saved = alerts;
	Save();
	emit SavedChanged();
}

double AlertPicture::Offset(uint64_t now) const
{
	const double round = size.width() - left + wordsWidth;
	return speed > 0 && now > start ? std::fmod(double(now - start) / 1e9 * speed, round) : 0.0;
}

static QImage Canvas(double width, double height)
{
	QImage image(std::max(1, int(std::ceil(width))), std::max(1, int(std::ceil(height))),
		     QImage::Format_RGBA8888_Premultiplied);
	image.fill(Qt::transparent);
	return image;
}

std::shared_ptr<AlertPicture> AlertStage::Paint(const Alert &alert, const QSize &size) const
{
	auto picture = std::make_shared<AlertPicture>();
	const double width = size.width(), height = size.height();
	const double bar = height * look.size;
	const double top = look.top ? height * look.margin : height - bar - height * look.margin;
	const double pad = bar * 0.34;
	const QColor color = look.colors[std::clamp(alert.level, 0, 2)];

	picture->size = size;
	picture->wordsTop = top;
	picture->start = started;
	picture->back = Canvas(width, height);
	{
		QPainter painter(&picture->back);
		QColor back = color.darker(165);
		back.setAlphaF(0.94f);
		painter.fillRect(QRectF(0, top, width, bar), back);
		painter.fillRect(QRectF(0, look.top ? top + bar - bar * 0.05 : top, width, bar * 0.05), color.lighter(135));
	}
	QFont font(look.font);
	font.setPixelSize(std::max(4, int(bar * 0.5)));
	const QString label = alert.label.simplified();
	picture->front = Canvas(width, height);
	if (!label.isEmpty()) {
		QFont strong(look.font);
		strong.setPixelSize(std::max(4, int(bar * 0.42)));
		strong.setBold(true);
		const double room = std::min(width * 0.4, QFontMetricsF(strong).horizontalAdvance(label) + pad * 2);
		QPainter painter(&picture->front);
		painter.setRenderHint(QPainter::TextAntialiasing);
		painter.fillRect(QRectF(0, top, room, bar), color);
		painter.setFont(strong);
		painter.setPen(Qt::white);
		painter.drawText(QRectF(pad, top, room - pad * 2, bar), Qt::AlignVCenter | Qt::AlignLeft,
				 QFontMetricsF(strong).elidedText(label, Qt::ElideRight, room - pad * 2 + 1));
		picture->left = std::floor(room);
	}
	QString text = alert.text;
	if (!look.scroll) {
		/* One that stands still has to fit. */
		const double room = width - picture->left - pad * 2;
		const double needed = QFontMetricsF(font).horizontalAdvance(text);
		if (needed > room) {
			font.setPixelSize(std::max(int(bar * 0.26), int(font.pixelSize() * room / needed)));
			text = QFontMetricsF(font).elidedText(text, Qt::ElideRight, room);
		}
	}
	picture->wordsWidth = std::ceil(QFontMetricsF(font).horizontalAdvance(text)) + pad;
	for (double x = 0; x < picture->wordsWidth; x += kPiece) {
		QImage piece = Canvas(std::min(double(kPiece), picture->wordsWidth - x), bar);
		QPainter painter(&piece);
		painter.setRenderHint(QPainter::TextAntialiasing);
		painter.setFont(font);
		painter.setPen(Qt::white);
		painter.drawText(QRectF(-x, 0, picture->wordsWidth, bar), Qt::AlignVCenter | Qt::AlignLeft, text);
		painter.end();
		picture->words.push_back(piece);
	}
	picture->speed = look.scroll ? width * look.speed / 100.0 : 0.0;
	return picture;
}

std::shared_ptr<AlertPicture> AlertStage::PaintCurrent(const QSize &size) const
{
	return running ? Paint(current, size) : nullptr;
}

/* Where the words are drawn when they have moved this far. */
static double WordsLeft(const AlertPicture &picture, double offset)
{
	const double room = picture.size.width() - picture.left;
	return picture.speed > 0 ? picture.size.width() - offset
				 : picture.left + std::max(0.0, (room - picture.wordsWidth) / 2);
}

QImage AlertStage::Still(const AlertPicture &picture, double offset)
{
	QImage image = picture.back;
	QPainter painter(&image);
	double x = WordsLeft(picture, offset);
	painter.setClipRect(QRectF(picture.left, 0, picture.size.width() - picture.left, picture.size.height()));
	for (const QImage &piece : picture.words) {
		painter.drawImage(QPointF(x, picture.wordsTop), piece);
		x += piece.width();
	}
	painter.setClipping(false);
	painter.drawImage(0, 0, picture.front);
	return image;
}

/* ------------------------------------------------------------------------- */

void AlertStage::Load()
{
	BPtr<char> path = GetAppConfigPathPtr(kConfigPath);
	OBSDataAutoRelease root = obs_data_create_from_json_file_safe(path, "bak");
	if (!root) {
		saved = {{tr("Please put your phone on silent."), tr("Notice"), 0},
			 {tr("The owner of the car with the lights on, please go to the car park."), tr("Attention"), 1},
			 {tr("Please leave by the nearest exit and follow the ushers."), tr("Urgent"), 2}};
		return;
	}
	OBSDataArrayAutoRelease items = obs_data_get_array(root, "alerts");
	for (size_t i = 0; i < obs_data_array_count(items); i++) {
		OBSDataAutoRelease item = obs_data_array_item(items, i);
		saved.push_back({QT_UTF8(obs_data_get_string(item, "text")), QT_UTF8(obs_data_get_string(item, "label")),
				 std::clamp(int(obs_data_get_int(item, "level")), 0, 2)});
	}
	OBSDataAutoRelease from = obs_data_get_obj(root, "look");
	if (from) {
		look.font = QT_UTF8(obs_data_get_string(from, "font"));
		look.size = std::clamp(obs_data_get_double(from, "size"), 0.04, 0.25);
		look.margin = std::clamp(obs_data_get_double(from, "margin"), 0.0, 0.3);
		look.top = obs_data_get_bool(from, "top");
		look.scroll = obs_data_get_bool(from, "scroll");
		look.speed = std::clamp(int(obs_data_get_int(from, "speed")), 2, 40);
		look.passes = std::clamp(int(obs_data_get_int(from, "passes")), 0, 99);
		look.seconds = std::clamp(int(obs_data_get_int(from, "seconds")), 0, 600);
		for (int i = 0; i < 3; i++) {
			const QColor color = QColor::fromString(
				QLatin1String(obs_data_get_string(from, ("color" + std::to_string(i)).c_str())));
			look.colors[i] = color.isValid() ? color : look.colors[i];
		}
	}
}

void AlertStage::Save() const
{
	OBSDataAutoRelease root = obs_data_create();
	OBSDataArrayAutoRelease items = obs_data_array_create();
	for (const Alert &alert : saved) {
		OBSDataAutoRelease item = obs_data_create();
		obs_data_set_string(item, "text", QT_TO_UTF8(alert.text));
		obs_data_set_string(item, "label", QT_TO_UTF8(alert.label));
		obs_data_set_int(item, "level", alert.level);
		obs_data_array_push_back(items, item);
	}
	OBSDataAutoRelease to = obs_data_create();
	obs_data_set_string(to, "font", QT_TO_UTF8(look.font));
	obs_data_set_double(to, "size", look.size);
	obs_data_set_double(to, "margin", look.margin);
	obs_data_set_bool(to, "top", look.top);
	obs_data_set_bool(to, "scroll", look.scroll);
	obs_data_set_int(to, "speed", look.speed);
	obs_data_set_int(to, "passes", look.passes);
	obs_data_set_int(to, "seconds", look.seconds);
	for (int i = 0; i < 3; i++) {
		obs_data_set_string(to, ("color" + std::to_string(i)).c_str(), QT_TO_UTF8(look.colors[i].name()));
	}
	obs_data_set_array(root, "alerts", items);
	obs_data_set_obj(root, "look", to);
	BPtr<char> path = GetAppConfigPathPtr(kConfigPath);
	obs_data_save_json_safe(root, path, "tmp", "bak");
}

/* ------------------------------------------------------------------------- */

/* Drawn once by the UI thread, then moved by the graphics thread, so that it
 * runs evenly whatever the controls are doing. */
class AlertSource : public QObject {
public:
	AlertSource()
	{
		moveToThread(qApp->thread());
		QMetaObject::invokeMethod(
			this,
			[this] {
				connect(&AlertStage::Get(), &AlertStage::Changed, this, &AlertSource::Repaint);
				Repaint();
			},
			Qt::QueuedConnection);
	}

	void Destroy()
	{
		obs_enter_graphics();
		Free();
		gs_texrender_destroy(target);
		target = nullptr;
		obs_leave_graphics();
		deleteLater();
	}

	void Tick()
	{
		obs_video_info ovi;
		if (!obs_get_video_info(&ovi)) {
			return;
		}
		const QSize next(int(ovi.base_width), int(ovi.base_height));
		bool changed;
		{
			std::lock_guard<std::mutex> lock(mutex);
			changed = next != size;
			size = next;
		}
		if (changed) {
			QMetaObject::invokeMethod(this, [this] { Repaint(); }, Qt::QueuedConnection);
		}
	}

	void Render()
	{
		bool fresh;
		{
			std::lock_guard<std::mutex> lock(mutex);
			fresh = changed;
			changed = false;
			if (fresh) {
				picture = next;
			}
		}
		if (fresh) {
			Free();
			if (picture) {
				back = Upload(picture->back);
				front = Upload(picture->front);
				for (const QImage &piece : picture->words) {
					words.push_back(Upload(piece));
				}
			}
		}
		if (!picture) {
			return;
		}
		const bool linear = gs_framebuffer_srgb_enabled();
		const uint32_t cx = uint32_t(picture->size.width()), cy = uint32_t(picture->size.height());
		if (!target) {
			target = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
		}
		/* On a picture of its own, so that nothing sticks out of a source
		 * that was made smaller in a scene. */
		gs_texrender_reset(target);
		if (gs_texrender_begin(target, cx, cy)) {
			vec4 clear;
			vec4_zero(&clear);
			gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
			gs_ortho(0.0f, float(cx), 0.0f, float(cy), -100.0f, 100.0f);
			gs_enable_framebuffer_srgb(false);
			gs_blend_state_push();
			gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
			Draw(back, 0, 0, false);
			float x = float(WordsLeft(*picture, picture->Offset(os_gettime_ns())));
			for (size_t i = 0; i < words.size(); i++) {
				if (x < float(cx) && x + float(picture->words[i].width()) > 0) {
					Draw(words[i], x, float(picture->wordsTop), false);
				}
				x += float(picture->words[i].width());
			}
			Draw(front, 0, 0, false);
			gs_blend_state_pop();
			gs_texrender_end(target);
		}
		gs_enable_framebuffer_srgb(true);
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
		Draw(gs_texrender_get_texture(target), 0, 0, true);
		gs_blend_state_pop();
		gs_enable_framebuffer_srgb(linear);
	}

	QSize Size()
	{
		std::lock_guard<std::mutex> lock(mutex);
		return size;
	}

private:
	std::mutex mutex;
	QSize size{1920, 1080};
	std::shared_ptr<AlertPicture> next;
	bool changed = false;
	/* Graphics thread */
	std::shared_ptr<AlertPicture> picture;
	gs_texrender_t *target = nullptr;
	gs_texture_t *back = nullptr;
	gs_texture_t *front = nullptr;
	std::vector<gs_texture_t *> words;

	static gs_texture_t *Upload(const QImage &image)
	{
		const uint8_t *data = image.constBits();
		return gs_texture_create(image.width(), image.height(), GS_RGBA, 1, &data, 0);
	}

	static void Draw(gs_texture_t *texture, float x, float y, bool srgb)
	{
		if (!texture) {
			return;
		}
		gs_effect_t *effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
		gs_eparam_t *image = gs_effect_get_param_by_name(effect, "image");
		srgb ? gs_effect_set_texture_srgb(image, texture) : gs_effect_set_texture(image, texture);
		gs_matrix_push();
		gs_matrix_translate3f(x, y, 0.0f);
		while (gs_effect_loop(effect, "Draw")) {
			gs_draw_sprite(texture, 0, 0, 0);
		}
		gs_matrix_pop();
	}

	void Free()
	{
		gs_texture_destroy(back);
		gs_texture_destroy(front);
		for (gs_texture_t *piece : words) {
			gs_texture_destroy(piece);
		}
		back = front = nullptr;
		words.clear();
	}

	void Repaint()
	{
		auto painted = AlertStage::Get().PaintCurrent(Size());
		std::lock_guard<std::mutex> lock(mutex);
		if (painted) {
			next = painted;
			changed = true;
		} else if (next) {
			/* The old one stays while the overlay fades away. */
			QTimer::singleShot(600, this, [this] {
				if (!AlertStage::Get().Running()) {
					std::lock_guard<std::mutex> later(mutex);
					next = nullptr;
					changed = true;
				}
			});
		}
	}
};

void RegisterAlertSource()
{
	static obs_source_info info = {};
	info.id = kAlertSourceId;
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_SRGB;
	info.icon_type = OBS_ICON_TYPE_TEXT;
	info.get_name = [](void *) {
		return "Live Alerts";
	};
	info.create = [](obs_data_t *, obs_source_t *) -> void * {
		return new AlertSource();
	};
	info.destroy = [](void *data) {
		static_cast<AlertSource *>(data)->Destroy();
	};
	info.video_tick = [](void *data, float) {
		static_cast<AlertSource *>(data)->Tick();
	};
	info.video_render = [](void *data, gs_effect_t *) {
		static_cast<AlertSource *>(data)->Render();
	};
	info.get_width = [](void *data) {
		return uint32_t(static_cast<AlertSource *>(data)->Size().width());
	};
	info.get_height = [](void *data) {
		return uint32_t(static_cast<AlertSource *>(data)->Size().height());
	};
	obs_register_source(&info);
}

} // namespace Live
