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

#include "ScriptureSource.hpp"
#include "PaintedSource.hpp"

#include <OBSApp.hpp>
#include <qt-wrappers.hpp>

#include <QFontInfo>
#include <QFontMetricsF>
#include <QPainter>
#include <QTextLayout>
#include <QTextOption>

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QPainterPath>
#include <QRawFont>
#include <cmath>
#include <mutex>

#include <algorithm>
#include <cstring>
#include <memory>

#include "moc_ScriptureSource.cpp"

namespace Live {

static constexpr const char *kConfigPath = "live-studio/scripture-themes.json";

ScriptureStage &ScriptureStage::Get()
{
	static ScriptureStage stage;
	return stage;
}

ScriptureStage::ScriptureStage()
{
	ScriptureTheme dusk;
	dusk.name = "Harbour Dusk";

	ScriptureTheme linen;
	linen.name = "Linen";
	linen.text = QColor(43, 38, 32);
	linen.accent = QColor(150, 74, 42);
	linen.top = QColor(247, 243, 234);
	linen.bottom = QColor(232, 224, 208);
	linen.shadow = false;
	linen.referenceFirst = true;

	ScriptureTheme strap;
	strap.name = "Lower Strap";
	strap.font = "Segoe UI";
	strap.size = 0.045;
	strap.top = QColor(16, 28, 40, 225);
	strap.bottom = QColor(16, 28, 40, 225);
	strap.area = 1;

	ScriptureTheme clear;
	clear.name = "Text Only";
	clear.font = "Segoe UI Semibold";
	clear.top = QColor(0, 0, 0, 0);
	clear.bottom = QColor(0, 0, 0, 0);

	ScriptureTheme gold;
	gold.name = "Midnight Gold";
	gold.weight = 600;
	gold.accent = QColor(236, 190, 92);
	gold.top = QColor(22, 20, 34);
	gold.bottom = QColor(6, 6, 12);
	gold.outline = 0;

	ScriptureTheme bold;
	bold.name = "Bold Outline";
	bold.font = "Segoe UI";
	bold.weight = 800;
	bold.accent = QColor(255, 214, 90);
	bold.top = bold.bottom = QColor(0, 0, 0, 0);
	bold.outline = 0.08;
	bold.shadow = false;

	/* Made for slides: a large heading above the text. */
	auto heading = [](const char *name, const char *font, QColor text, QColor accent, QColor top, QColor bottom) {
		ScriptureTheme theme;
		theme.name = name;
		theme.font = font;
		theme.text = text;
		theme.accent = accent;
		theme.top = top;
		theme.bottom = bottom;
		theme.size = 0.07;
		theme.captionScale = 1.6;
		theme.referenceFirst = true;
		theme.shadow = false;
		theme.lineHeight = 1.25;
		return theme;
	};
	ScriptureTheme welcome = heading("Royal Welcome", "Georgia", QColor(236, 228, 255), Qt::white, QColor(74, 34, 132),
					 QColor(28, 14, 66));
	ScriptureTheme notice = heading("Notice Board", "Segoe UI", QColor(224, 233, 245), QColor(255, 150, 60),
					QColor(14, 34, 66), QColor(8, 20, 42));
	notice.align = 0;
	ScriptureTheme paper = heading("Clean Paper", "Segoe UI", QColor(44, 52, 64), QColor(12, 84, 190),
				       QColor(255, 255, 255), QColor(238, 242, 248));
	paper.align = 0;
	ScriptureTheme amber = heading("Golden Hour", "Georgia", QColor(255, 240, 214), QColor(255, 206, 110),
				       QColor(122, 52, 22), QColor(46, 18, 14));
	ScriptureTheme night = heading("Sermon Night", "Georgia", QColor(222, 224, 236), QColor(236, 190, 92),
				       QColor(24, 22, 40), QColor(6, 6, 12));
	ScriptureTheme green = heading("Evergreen", "Segoe UI", QColor(226, 242, 232), QColor(158, 232, 170),
				       QColor(16, 72, 52), QColor(8, 36, 30));

	themes = {dusk, linen, strap, clear, gold, bold, welcome, notice, paper, amber, night, green};
	for (ScriptureTheme &theme : themes) {
		theme.builtIn = true;
	}
	activeTheme = dusk.name;
	Load();
}

void ScriptureStage::Show(const QString &reference_, const QString &text_, const QString &translation_,
			  const QString &look, const QString &rights_)
{
	picture = QImage();
	contentTheme = look;
	rights = rights_;
	reference = reference_;
	text = text_;
	translation = translation_;
	visible = true;
	emit Changed();
}

void ScriptureStage::ShowPicture(const QImage &image)
{
	picture = image;
	visible = true;
	emit Changed();
}

QImage ScriptureStage::PaintPicture(const QImage &picture, const QSize &size)
{
	QImage image(size, QImage::Format_RGBA8888_Premultiplied);
	image.fill(Qt::black);
	QPainter painter(&image);
	painter.setRenderHint(QPainter::SmoothPixmapTransform);
	const QSizeF scaled = QSizeF(picture.size()).scaled(size, Qt::KeepAspectRatio);
	QRectF target(QPointF(), scaled);
	target.moveCenter(QRectF(QPointF(), size).center());
	painter.drawImage(target, picture);
	return image;
}

void ScriptureStage::Hide()
{
	visible = false;
	emit Changed();
}

const ScriptureTheme &ScriptureStage::Theme(const QString &name) const
{
	for (const ScriptureTheme &theme : themes) {
		if (theme.name == name) {
			return theme;
		}
	}
	return themes.front();
}

void ScriptureStage::SetActiveTheme(const QString &name)
{
	activeTheme = Theme(name).name;
	Save();
	emit ActiveChanged();
	emit Changed();
}

void ScriptureStage::SaveTheme(const ScriptureTheme &theme)
{
	auto found = std::find_if(themes.begin(), themes.end(),
				  [&](const ScriptureTheme &other) { return other.name == theme.name; });
	if (found == themes.end()) {
		themes.push_back(theme);
	} else if (!found->builtIn) {
		*found = theme;
	}
	Save();
	emit ThemesChanged();
	emit Changed();
}

void ScriptureStage::DeleteTheme(const QString &name)
{
	themes.erase(std::remove_if(themes.begin(), themes.end(),
				    [&](const ScriptureTheme &theme) {
					    return theme.name == name && !theme.builtIn;
				    }),
		     themes.end());
	activeTheme = Theme(activeTheme).name;
	Save();
	emit ThemesChanged();
	emit Changed();
}

QImage ScriptureStage::Render(const QString &themeName, const QSize &size) const
{
	if (!visible) {
		QImage image(size, QImage::Format_RGBA8888_Premultiplied);
		image.fill(Qt::transparent);
		return image;
	}
	if (!picture.isNull()) {
		return PaintPicture(picture, size);
	}
	const QString look = !themeName.isEmpty() ? themeName : !contentTheme.isEmpty() ? contentTheme : activeTheme;
	return Paint(Theme(look), size, reference, text, translation, rights);
}

static constexpr Qt::AlignmentFlag kSides[] = {Qt::AlignLeft, Qt::AlignHCenter, Qt::AlignRight};

/* Themes are drawn often; their picture is only read when it changes. */
static QImage Background(const ScriptureTheme &theme, const QSize &size)
{
	static std::mutex lock;
	static QHash<QString, QImage> cache;
	static QString openedKey;
	static QImage opened;
	std::lock_guard<std::mutex> guard(lock);
	const QFileInfo file(theme.image);
	const QString version = QString("%1|%2").arg(theme.image).arg(file.lastModified().toMSecsSinceEpoch());
	QString key = version;
	for (const double value : {double(size.width()), double(size.height()), double(theme.imageFit), theme.imageBlur,
				   theme.imageZoom, theme.imageX, theme.imageY, theme.imageOpacity, theme.imageDark}) {
		key += QString("|%1").arg(value);
	}
	if (auto found = cache.constFind(key); found != cache.constEnd()) {
		return *found;
	}
	/* Kept, so that moving and zooming in the editor is smooth. */
	if (openedKey != version) {
		opened = QImage(theme.image);
		openedKey = version;
		if (opened.width() > 3840 || opened.height() > 3840) {
			opened = opened.scaled(3840, 3840, Qt::KeepAspectRatio, Qt::SmoothTransformation);
		}
	}
	if (opened.isNull() || size.isEmpty()) {
		return {};
	}
	const auto mode = theme.imageFit == 1   ? Qt::KeepAspectRatio
			  : theme.imageFit == 2 ? Qt::IgnoreAspectRatio
						: Qt::KeepAspectRatioByExpanding;
	/* Whatever does not fit is cut off, at the sides that were chosen. */
	const QSizeF whole = QSizeF(opened.size()).scaled(size, mode) * theme.imageZoom;
	const QRectF target((size.width() - whole.width()) * theme.imageX, (size.height() - whole.height()) * theme.imageY,
			    whole.width(), whole.height());
	QImage picture(size, QImage::Format_RGBA8888_Premultiplied);
	picture.fill(Qt::transparent);
	QPainter painter(&picture);
	painter.setRenderHint(QPainter::SmoothPixmapTransform);
	/* Large steps down are only smooth when done beforehand. */
	const QSize small = whole.toSize().expandedTo({1, 1});
	painter.drawImage(target, small.width() < opened.width() / 2
					  ? opened.scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
					  : opened);
	painter.end();
	if (theme.imageBlur > 0) {
		const QSize full = picture.size();
		const double shrink = 1 + theme.imageBlur * 40;
		picture = picture.scaled((QSizeF(full) / shrink).toSize().expandedTo({2, 2}), Qt::IgnoreAspectRatio,
					 Qt::SmoothTransformation)
				  .scaled(full, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
	}
	picture = picture.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
	painter.begin(&picture);
	if (theme.imageDark > 0) {
		painter.setCompositionMode(QPainter::CompositionMode_SourceAtop);
		painter.fillRect(picture.rect(), QColor::fromRgbF(0, 0, 0, float(theme.imageDark)));
	}
	if (theme.imageOpacity < 1) {
		painter.setCompositionMode(QPainter::CompositionMode_DestinationIn);
		painter.fillRect(picture.rect(), QColor::fromRgbF(0, 0, 0, float(theme.imageOpacity)));
	}
	painter.end();
	if (cache.size() > 12) {
		cache.clear();
	}
	cache.insert(key, picture);
	return picture;
}

static qreal LayoutText(QTextLayout &layout, qreal width, const ScriptureTheme &theme)
{
	QTextOption option(kSides[theme.align]);
	option.setWrapMode(QTextOption::WordWrap);
	layout.setTextOption(option);
	layout.beginLayout();
	qreal height = 0;
	for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine()) {
		line.setLineWidth(width);
		line.setPosition({0, height});
		height += line.height() * theme.lineHeight;
	}
	layout.endLayout();
	return height;
}

/* A font that knows how to stack a tone mark on a dotted letter gives the pair
 * the width of the letter alone. Others put the mark beside the letter, or
 * borrow the letter from another font. */
static bool StacksMarks(const QString &family)
{
	QFont font(family);
	font.setPixelSize(100);
	if (!QRawFont::fromFont(font).supportsCharacter(QChar(0x1ECD))) {
		return false;
	}
	const QFontMetricsF metrics(font);
	const QString letter(QChar(0x1ECD));
	return std::abs(metrics.horizontalAdvance(letter + QChar(0x0301)) - metrics.horizontalAdvance(letter)) < 2.0;
}

/* Yoruba and Igbo need such a font. The theme's own is kept when it will do. */
static QString FamilyFor(const QString &family, const QString &text)
{
	const bool marks = std::any_of(text.begin(), text.end(),
				       [](QChar c) { return c.unicode() >= 0x0300 && c.unicode() <= 0x036F; });
	if (!marks) {
		return family;
	}
	static std::mutex lock;
	static QHash<QString, QString> known;
	std::lock_guard<std::mutex> guard(lock);
	auto found = known.constFind(family);
	if (found != known.constEnd()) {
		return *found;
	}
	const bool serif = family == "Georgia" || family == "Times New Roman" || family == "Cambria" ||
			   family == "Constantia" || family == "Palatino Linotype";
	QStringList choices{family};
	choices += serif ? QStringList{"Cambria", "Times New Roman", "Segoe UI"}
			 : QStringList{"Segoe UI", "Calibri", "Arial"};
	QString chosen = family;
	for (const QString &choice : choices) {
		if (StacksMarks(choice)) {
			chosen = choice;
			break;
		}
	}
	known.insert(family, chosen);
	return chosen;
}

QImage ScriptureStage::Paint(const ScriptureTheme &theme, const QSize &size, const QString &reference,
			     const QString &text, const QString &translation, const QString &rights)
{
	QImage image(size, QImage::Format_RGBA8888_Premultiplied);
	image.fill(Qt::transparent);
	QPainter painter(&image);
	painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);

	const qreal width = size.width(), height = size.height();
	QRectF panel(0, 0, width, height);
	if (theme.area == 1) {
		panel = QRectF(width * 0.06, height * 0.68, width * 0.88, height * 0.26);
	} else if (theme.area == 2) {
		const qreal wide = width * theme.boxWidth, high = height * theme.boxHeight;
		panel = QRectF((width - wide) * theme.boxX, (height - high) * theme.boxY, wide, high);
	}
	/* From edge to edge at any angle. */
	const qreal turn = theme.colorAngle * 3.14159265358979 / 180;
	const QPointF direction(-std::sin(turn), std::cos(turn));
	const qreal reach = (std::abs(direction.x()) * panel.width() + std::abs(direction.y()) * panel.height()) / 2;
	QLinearGradient gradient(panel.center() - direction * reach, panel.center() + direction * reach);
	auto strength = [&](QColor color) {
		color.setAlphaF(float(color.alphaF() * theme.colorStrength));
		return color;
	};
	gradient.setColorAt(0, strength(theme.top));
	gradient.setColorAt(1, strength(theme.bottom));
	QPainterPath shape;
	const qreal corner = theme.area ? height * theme.corners : 0;
	shape.addRoundedRect(panel, corner, corner);

	const QImage background = theme.image.isEmpty() ? QImage() : Background(theme, panel.size().toSize());
	if (!background.isNull()) {
		/* As a brush the corners stay smooth. */
		QBrush brush(background);
		brush.setTransform(QTransform::fromTranslate(panel.left(), panel.top())
					   .scale(panel.width() / background.width(), panel.height() / background.height()));
		painter.fillPath(shape, brush);
	}
	painter.fillPath(shape, gradient);
	if (theme.area == 1) {
		QPainterPath stripe;
		stripe.addRect(QRectF(panel.left(), panel.top(), width * 0.006, panel.height()));
		painter.fillPath(corner > 0 ? stripe.intersected(shape) : stripe, theme.accent);
	}

	const qreal marginX = theme.area == 1 ? width * 0.03 : panel.width() * theme.margin;
	const qreal marginY = theme.area == 1 ? height * 0.02 : panel.height() * theme.margin;
	QRectF content = panel.adjusted(marginX, marginY, -marginX, -marginY);
	QString caption = translation.isEmpty() ? reference
			  : reference.isEmpty() ? translation
						: reference + "  ·  " + translation;

	/* Song lines keep their breaks. */
	QString wrapped = (theme.capitals ? text.toUpper() : text).normalized(QString::NormalizationForm_C);
	wrapped.replace('\n', QChar::LineSeparator);

	qreal pixel = height * theme.size;
	const qreal smallest = height * 0.018;
	qreal bodyHeight = 0, captionHeight = 0;
	const QString family = FamilyFor(theme.font, wrapped + caption);
	QFont font(family), captionFont(family);
	font.setWeight(QFont::Weight(theme.weight));
	font.setLetterSpacing(QFont::PercentageSpacing, 100 + theme.letterSpacing);
	std::unique_ptr<QTextLayout> body;
	for (;;) {
		font.setPixelSize(std::max(1, int(pixel)));
		captionFont.setPixelSize(std::max(1, int(std::max(pixel * theme.captionScale, smallest))));
		captionFont.setBold(true);
		const QFontMetricsF captionSize(captionFont);
		captionHeight = caption.isEmpty() ? 0 : captionSize.height() * 1.5;
		const bool captionFits = captionSize.horizontalAdvance(caption) <= content.width();
		body = std::make_unique<QTextLayout>(wrapped, font);
		bodyHeight = LayoutText(*body, content.width(), theme);
		if ((captionFits && bodyHeight + captionHeight <= content.height()) || pixel <= smallest) {
			break;
		}
		pixel *= 0.93;
	}

	const qreal room = std::max(0.0, content.height() - bodyHeight - captionHeight);
	qreal y = content.top() + room * theme.vertical / 2;
	qreal captionY = theme.referenceFirst ? y : y + bodyHeight;
	qreal bodyY = theme.referenceFirst ? y + captionHeight : y;
	QRectF captionRect(content.left(), captionY, content.width(), captionHeight);

	const int side = int(kSides[theme.align]) | int(Qt::AlignVCenter);
	if (theme.shadow) {
		qreal offset = std::max(1.0, height * 0.0025);
		painter.setPen(QColor(0, 0, 0, 170));
		body->draw(&painter, {content.left() + offset, bodyY + offset});
		painter.setFont(captionFont);
		painter.drawText(captionRect.translated(offset, offset), side, caption);
	}
	if (theme.outline > 0) {
		QTextLayout::FormatRange all;
		all.length = int(wrapped.size());
		all.format.setTextOutline(QPen(theme.outlineColor, pixel * theme.outline * 2, Qt::SolidLine, Qt::RoundCap,
					       Qt::RoundJoin));
		body->draw(&painter, {content.left(), bodyY}, {all});
		QPainterPath path;
		const QFontMetricsF metrics(captionFont);
		const qreal wide = metrics.horizontalAdvance(caption);
		path.addText(captionRect.left() + (captionRect.width() - wide) * theme.align / 2,
			     captionRect.center().y() + (metrics.ascent() - metrics.descent()) / 2, captionFont, caption);
		painter.strokePath(path, all.format.textOutline());
	}
	painter.setPen(theme.text);
	body->draw(&painter, {content.left(), bodyY});
	painter.setFont(captionFont);
	painter.setPen(theme.accent);
	painter.drawText(captionRect, side, caption);
	if (!rights.isEmpty()) {
		QFont small("Segoe UI");
		small.setPixelSize(std::max(1, int(height * 0.014)));
		painter.setFont(small);
		QColor quiet = theme.text;
		quiet.setAlphaF(0.75f);
		painter.setPen(quiet);
		const qreal inset = width * 0.02;
		painter.drawText(panel.adjusted(inset, 0, -inset, -height * 0.008),
				 int(Qt::AlignHCenter) | int(Qt::AlignBottom) | int(Qt::TextWordWrap), rights);
	}
	return image;
}

struct FractionField {
	const char *key;
	double ScriptureTheme::*value;
	double low, high;
};
static constexpr FractionField kFractions[] = {
	{"color_angle", &ScriptureTheme::colorAngle, 0, 360},
	{"color_strength", &ScriptureTheme::colorStrength, 0, 1},
	{"box_width", &ScriptureTheme::boxWidth, 0.1, 1},
	{"box_height", &ScriptureTheme::boxHeight, 0.1, 1},
	{"box_x", &ScriptureTheme::boxX, 0, 1},
	{"box_y", &ScriptureTheme::boxY, 0, 1},
	{"corners", &ScriptureTheme::corners, 0, 0.2},
	{"image_zoom", &ScriptureTheme::imageZoom, 1, 4},
	{"image_x", &ScriptureTheme::imageX, 0, 1},
	{"image_y", &ScriptureTheme::imageY, 0, 1},
	{"image_opacity", &ScriptureTheme::imageOpacity, 0, 1},
	{"image_dark", &ScriptureTheme::imageDark, 0, 1},
};

static ScriptureTheme FromData(obs_data_t *item)
{
	auto color = [&](const char *key, const QColor &usual) {
		const QColor value = QColor::fromString(QLatin1String(obs_data_get_string(item, key)));
		return value.isValid() ? value : usual;
	};
	ScriptureTheme theme;
	obs_data_set_default_double(item, "size", theme.size);
	obs_data_set_default_int(item, "weight", theme.weight);
	obs_data_set_default_double(item, "line_height", theme.lineHeight);
	obs_data_set_default_int(item, "align", theme.align);
	obs_data_set_default_int(item, "vertical", theme.vertical);
	obs_data_set_default_string(item, "outline_color", "#ff000000");
	obs_data_set_default_double(item, "caption_scale", theme.captionScale);
	obs_data_set_default_double(item, "margin", theme.margin);
	/* Themes from before the area could be chosen. */
	obs_data_set_default_int(item, "area", obs_data_get_bool(item, "lower_third") ? 1 : 0);
	for (const FractionField &field : kFractions) {
		obs_data_set_default_double(item, field.key, theme.*field.value);
		theme.*field.value = std::clamp(obs_data_get_double(item, field.key), field.low, field.high);
	}
	theme.area = std::clamp(int(obs_data_get_int(item, "area")), 0, 2);
	theme.name = QT_UTF8(obs_data_get_string(item, "name")).trimmed();
	theme.font = QT_UTF8(obs_data_get_string(item, "font"));
	theme.size = std::clamp(obs_data_get_double(item, "size"), 0.02, 0.2);
	theme.text = color("text", Qt::white);
	theme.accent = color("accent", Qt::white);
	theme.top = color("top", Qt::black);
	theme.bottom = color("bottom", Qt::black);
	theme.image = QT_UTF8(obs_data_get_string(item, "image"));
	theme.shadow = obs_data_get_bool(item, "shadow");
	theme.referenceFirst = obs_data_get_bool(item, "reference_first");
	theme.weight = std::clamp(int(obs_data_get_int(item, "weight")), 100, 900);
	theme.lineHeight = std::clamp(obs_data_get_double(item, "line_height"), 0.8, 2.5);
	theme.letterSpacing = std::clamp(obs_data_get_double(item, "letter_spacing"), -10.0, 50.0);
	theme.align = std::clamp(int(obs_data_get_int(item, "align")), 0, 2);
	theme.vertical = std::clamp(int(obs_data_get_int(item, "vertical")), 0, 2);
	theme.capitals = obs_data_get_bool(item, "capitals");
	theme.outline = std::clamp(obs_data_get_double(item, "outline"), 0.0, 0.2);
	theme.outlineColor = color("outline_color", Qt::black);
	theme.captionScale = std::clamp(obs_data_get_double(item, "caption_scale"), 0.3, 2.5);
	theme.margin = std::clamp(obs_data_get_double(item, "margin"), 0.0, 0.3);
	theme.imageFit = std::clamp(int(obs_data_get_int(item, "image_fit")), 0, 2);
	theme.imageBlur = std::clamp(obs_data_get_double(item, "image_blur"), 0.0, 1.0);
	return theme;
}

static OBSDataAutoRelease ToData(const ScriptureTheme &theme)
{
	OBSDataAutoRelease item = obs_data_create();
	auto color = [&](const char *key, const QColor &value) {
		obs_data_set_string(item, key, QT_TO_UTF8(value.name(QColor::HexArgb)));
	};
	obs_data_set_string(item, "name", QT_TO_UTF8(theme.name));
	obs_data_set_string(item, "font", QT_TO_UTF8(theme.font));
	obs_data_set_double(item, "size", theme.size);
	color("text", theme.text);
	color("accent", theme.accent);
	color("top", theme.top);
	color("bottom", theme.bottom);
	obs_data_set_string(item, "image", QT_TO_UTF8(theme.image));
	obs_data_set_int(item, "area", theme.area);
	/* For older versions. */
	obs_data_set_bool(item, "lower_third", theme.area == 1);
	for (const FractionField &field : kFractions) {
		obs_data_set_double(item, field.key, theme.*field.value);
	}
	obs_data_set_bool(item, "shadow", theme.shadow);
	obs_data_set_bool(item, "reference_first", theme.referenceFirst);
	obs_data_set_int(item, "weight", theme.weight);
	obs_data_set_double(item, "line_height", theme.lineHeight);
	obs_data_set_double(item, "letter_spacing", theme.letterSpacing);
	obs_data_set_int(item, "align", theme.align);
	obs_data_set_int(item, "vertical", theme.vertical);
	obs_data_set_bool(item, "capitals", theme.capitals);
	obs_data_set_double(item, "outline", theme.outline);
	color("outline_color", theme.outlineColor);
	obs_data_set_double(item, "caption_scale", theme.captionScale);
	obs_data_set_double(item, "margin", theme.margin);
	obs_data_set_int(item, "image_fit", theme.imageFit);
	obs_data_set_double(item, "image_blur", theme.imageBlur);
	return item;
}

QString ScriptureStage::FreeName(const QString &name) const
{
	auto taken = [&](const QString &wanted) {
		return std::any_of(themes.begin(), themes.end(),
				   [&](const ScriptureTheme &theme) { return theme.name == wanted; });
	};
	QString result = name;
	for (int i = 2; taken(result); i++) {
		result = QString("%1 %2").arg(name).arg(i);
	}
	return result;
}

bool ScriptureStage::Export(const ScriptureTheme &theme, const QString &path)
{
	OBSDataAutoRelease item = ToData(theme);
	QFile picture(theme.image);
	if (!theme.image.isEmpty() && picture.open(QIODevice::ReadOnly)) {
		obs_data_set_string(item, "image", QT_TO_UTF8(QFileInfo(picture).fileName()));
		obs_data_set_string(item, "picture", picture.readAll().toBase64().constData());
	} else {
		/* Where it used to be is nobody else's business. */
		obs_data_set_string(item, "image", "");
	}
	obs_data_set_string(item, "type", "livestudio-theme");
	return obs_data_save_json(item, QT_TO_UTF8(path));
}

QString ScriptureStage::Import(const QString &path)
{
	OBSDataAutoRelease item = obs_data_create_from_json_file(QT_TO_UTF8(path));
	if (!item || strcmp(obs_data_get_string(item, "type"), "livestudio-theme") != 0) {
		return {};
	}
	ScriptureTheme theme = FromData(item);
	const QByteArray data = QByteArray::fromBase64(obs_data_get_string(item, "picture"));
	theme.image.clear();
	if (const QImage picture = QImage::fromData(data); !picture.isNull()) {
		BPtr<char> folder = GetAppConfigPathPtr("live-studio/backgrounds");
		os_mkdirs(folder);
		/* Named after its contents, never after what the file says. */
		const QString target = QDir(QT_UTF8(folder)).filePath(
			QCryptographicHash::hash(data, QCryptographicHash::Sha1).toHex().left(16) + ".png");
		if (QFile::exists(target) || picture.save(target)) {
			theme.image = target;
		}
	}
	theme.name = FreeName(theme.name.isEmpty() ? QFileInfo(path).completeBaseName() : theme.name);
	SaveTheme(theme);
	return theme.name;
}

void ScriptureStage::Load()
{
	BPtr<char> path = GetAppConfigPathPtr(kConfigPath);
	OBSDataAutoRelease root = obs_data_create_from_json_file_safe(path, "bak");
	if (!root) {
		return;
	}
	OBSDataArrayAutoRelease items = obs_data_get_array(root, "themes");
	for (size_t i = 0; i < obs_data_array_count(items); i++) {
		OBSDataAutoRelease item = obs_data_array_item(items, i);
		ScriptureTheme theme = FromData(item);
		if (!theme.name.isEmpty()) {
			/* A later version may bring a theme with the same name. */
			theme.name = FreeName(theme.name);
			themes.push_back(theme);
		}
	}
	activeTheme = Theme(QT_UTF8(obs_data_get_string(root, "active"))).name;
}

void ScriptureStage::Save() const
{
	OBSDataAutoRelease root = obs_data_create();
	OBSDataArrayAutoRelease items = obs_data_array_create();
	for (const ScriptureTheme &theme : themes) {
		if (!theme.builtIn) {
			OBSDataAutoRelease item = ToData(theme);
			obs_data_array_push_back(items, item);
		}
	}
	obs_data_set_array(root, "themes", items);
	obs_data_set_string(root, "active", QT_TO_UTF8(activeTheme));
	BPtr<char> path = GetAppConfigPathPtr(kConfigPath);
	obs_data_save_json_safe(root, path, "tmp", "bak");
}

/* ------------------------------------------------------------------------- */

void RegisterScriptureSource()
{
	static obs_source_info info = {};
	SetupPaintedSource(info);
	info.id = kScriptureSourceId;
	info.get_name = [](void *) {
		return "Live Scripture";
	};
	info.create = [](obs_data_t *settings, obs_source_t *) -> void * {
		return new PaintedSource(settings, &ScriptureStage::Get(), [](const QString &look, const QSize &size) {
			return ScriptureStage::Get().Render(look, size);
		});
	};
	info.get_properties = [](void *) {
		obs_properties_t *properties = obs_properties_create();
		obs_property_t *list = obs_properties_add_list(properties, "theme", "Theme", OBS_COMBO_TYPE_LIST,
							       OBS_COMBO_FORMAT_STRING);
		obs_property_list_add_string(list, "Same as the Worship Desk", "");
		for (const ScriptureTheme &theme : ScriptureStage::Get().Themes()) {
			obs_property_list_add_string(list, QT_TO_UTF8(theme.name), QT_TO_UTF8(theme.name));
		}
		return properties;
	};
	obs_register_source(&info);
}

} // namespace Live
