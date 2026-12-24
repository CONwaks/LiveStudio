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
#include <qt-wrappers.hpp>

#include <QApplication>
#include <QImage>
#include <QObject>
#include <QString>

#include <functional>
#include <mutex>

namespace Live {

/* A full-frame source whose picture is drawn with QPainter. `stage` must have
 * a Changed() signal and outlive every source. */
/* Painted on the UI thread whenever the stage changes, uploaded by the
 * graphics thread on the next frame. */
class PaintedSource : public QObject {
	Q_OBJECT

public:
	using Painter = std::function<QImage(const QString &look, const QSize &size)>;

	PaintedSource(obs_data_t *settings, QObject *stage, Painter painter_) : painter(std::move(painter_))
	{
		moveToThread(qApp->thread());
		Update(settings);
		QMetaObject::invokeMethod(
			this,
			[this, stage] {
				connect(stage, SIGNAL(Changed()), this, SLOT(Repaint()));
				Repaint();
			},
			Qt::QueuedConnection);
	}

	void Update(obs_data_t *settings)
	{
		{
			std::lock_guard<std::mutex> lock(mutex);
			look = QT_UTF8(obs_data_get_string(settings, "theme"));
		}
		QMetaObject::invokeMethod(this, &PaintedSource::Repaint, Qt::QueuedConnection);
	}

	/* The object may be destroyed from any OBS thread, but has queued calls
	 * and connections on the UI thread. */
	void Destroy()
	{
		obs_enter_graphics();
		gs_texture_destroy(texture);
		texture = nullptr;
		obs_leave_graphics();
		deleteLater();
	}

	void Tick()
	{
		obs_video_info ovi;
		if (!obs_get_video_info(&ovi)) {
			return;
		}
		bool changed = false;
		{
			std::lock_guard<std::mutex> lock(mutex);
			QSize next(int(ovi.base_width), int(ovi.base_height));
			if (next != size) {
				size = next;
				changed = true;
			}
		}
		if (changed) {
			QMetaObject::invokeMethod(this, &PaintedSource::Repaint, Qt::QueuedConnection);
		}
	}

	void Render()
	{
		QImage next;
		{
			std::lock_guard<std::mutex> lock(mutex);
			std::swap(next, pending);
		}
		if (!next.isNull()) {
			gs_texture_destroy(texture);
			const uint8_t *data = next.constBits();
			texture = gs_texture_create(next.width(), next.height(), GS_RGBA, 1, &data, 0);
		}
		if (!texture) {
			return;
		}
		const bool previous = gs_framebuffer_srgb_enabled();
		gs_enable_framebuffer_srgb(true);
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
		gs_effect_t *effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
		gs_effect_set_texture_srgb(gs_effect_get_param_by_name(effect, "image"), texture);
		while (gs_effect_loop(effect, "Draw")) {
			gs_draw_sprite(texture, 0, 0, 0);
		}
		gs_blend_state_pop();
		gs_enable_framebuffer_srgb(previous);
	}

	QSize Size()
	{
		std::lock_guard<std::mutex> lock(mutex);
		return size;
	}

private:
	Painter painter;
	std::mutex mutex;
	QString look;
	QSize size{1920, 1080};
	QImage pending;
	gs_texture_t *texture = nullptr;

private slots:
	void Repaint()
	{
		QString name;
		QSize target;
		{
			std::lock_guard<std::mutex> lock(mutex);
			name = look;
			target = size;
		}
		QImage image = painter(name, target);
		std::lock_guard<std::mutex> lock(mutex);
		pending = image;
	}
};

/* Fills in everything but the names, create and properties. */
inline void SetupPaintedSource(obs_source_info &info)
{
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_SRGB;
	info.icon_type = OBS_ICON_TYPE_TEXT;
	info.destroy = [](void *data) {
		static_cast<PaintedSource *>(data)->Destroy();
	};
	info.update = [](void *data, obs_data_t *settings) {
		static_cast<PaintedSource *>(data)->Update(settings);
	};
	info.video_tick = [](void *data, float) {
		static_cast<PaintedSource *>(data)->Tick();
	};
	info.video_render = [](void *data, gs_effect_t *) {
		static_cast<PaintedSource *>(data)->Render();
	};
	info.get_width = [](void *data) {
		return uint32_t(static_cast<PaintedSource *>(data)->Size().width());
	};
	info.get_height = [](void *data) {
		return uint32_t(static_cast<PaintedSource *>(data)->Size().height());
	};
}

} // namespace Live
