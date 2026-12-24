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

#include <QColor>
#include <QImage>
#include <QObject>
#include <QString>

#include <vector>

namespace Live {

constexpr const char *kScriptureSourceId = "live_scripture_source";

struct ScriptureTheme {
	QString name;
	QString font = "Georgia";
	/* Largest text size as a fraction of the picture height; long passages
	 * shrink until they fit. */
	double size = 0.075;
	QColor text = Qt::white;
	QColor accent = QColor(120, 200, 190);
	QColor top = QColor(18, 32, 47);
	QColor bottom = QColor(9, 16, 24);
	double colorAngle = 0;    /* of the change from top to bottom, degrees */
	double colorStrength = 1; /* of both colours, 0-1 */
	QString image;
	/* Where the background and the text are: 0 whole screen, 1 lower
	 * third, 2 the box below, in fractions of the picture. */
	int area = 0;
	double boxWidth = 0.8, boxHeight = 0.5, boxX = 0.5, boxY = 0.5;
	double corners = 0; /* fraction of the picture height */
	bool shadow = true;
	bool referenceFirst = false;
	int weight = 400;
	double lineHeight = 1.12;
	double letterSpacing = 0; /* percent added */
	int align = 1;            /* 0 left, 1 centre, 2 right */
	int vertical = 1;         /* 0 top, 1 middle, 2 bottom */
	bool capitals = false;
	double outline = 0; /* fraction of the text size */
	QColor outlineColor = Qt::black;
	/* Size of the reference or heading beside that of the text. */
	double captionScale = 0.55;
	double margin = 0.1; /* fraction of the picture */
	int imageFit = 0;    /* 0 fill, 1 show all, 2 stretch */
	double imageBlur = 0; /* 0-1 */
	double imageZoom = 1; /* 1-4 */
	double imageX = 0.5, imageY = 0.5; /* which part shows, 0-1 */
	double imageOpacity = 1;
	double imageDark = 0; /* 0-1 */
	bool builtIn = false;
};

/* The verse on air and the available looks. UI thread only. */
class ScriptureStage : public QObject {
	Q_OBJECT

public:
	static ScriptureStage &Get();

	/* `look` names a theme for this content only, empty for the active one. */
	void Show(const QString &reference, const QString &text, const QString &translation,
		  const QString &look = QString(), const QString &rights = QString());
	void ShowPicture(const QImage &picture);
	void Hide();
	bool Visible() const { return visible; }

	const std::vector<ScriptureTheme> &Themes() const { return themes; }
	const ScriptureTheme &Theme(const QString &name) const;
	QString ActiveTheme() const { return activeTheme; }
	void SetActiveTheme(const QString &name);
	void SaveTheme(const ScriptureTheme &theme);
	void DeleteTheme(const QString &name);
	/* A free name made from this one. */
	QString FreeName(const QString &name) const;
	/* One theme in a file of its own, with its picture. */
	static bool Export(const ScriptureTheme &theme, const QString &path);
	/* Returns the name of the new theme, or empty. */
	QString Import(const QString &path);

	QImage Render(const QString &themeName, const QSize &size) const;
	static QImage Paint(const ScriptureTheme &theme, const QSize &size, const QString &reference,
			    const QString &text, const QString &translation, const QString &rights = QString());
	static QImage PaintPicture(const QImage &picture, const QSize &size);

signals:
	void Changed();
	void ThemesChanged();
	void ActiveChanged();

private:
	ScriptureStage();
	void Load();
	void Save() const;

	std::vector<ScriptureTheme> themes;
	QString activeTheme;
	QString reference, text, translation;
	QString contentTheme;
	QString rights;
	QImage picture;
	bool visible = false;
};

void RegisterScriptureSource();

} // namespace Live
