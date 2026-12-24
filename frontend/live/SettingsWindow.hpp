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

#include <QDialog>

class QComboBox;
class QFormLayout;
class QLabel;
class QListWidget;
class QPushButton;
class QStackedWidget;

namespace Live {

/* Scripture, themes, songs and listening. Everything applies at once, so it
 * can stay open beside the service. */
class SettingsWindow : public QDialog {
	Q_OBJECT

public:
	enum Page { Scripture, Themes, Songs, Listening };
	static void Open(QWidget *parent, Page page = Scripture);

private:
	QListWidget *index;
	QStackedWidget *pages;
	QComboBox *bible = nullptr;
	QComboBox *second = nullptr;
	QLabel *notice = nullptr;
	QPushButton *removeBible = nullptr;
	QListWidget *themes = nullptr;

	explicit SettingsWindow(QWidget *parent);
	QFormLayout *AddPage(const QString &title);
	void ScripturePage();
	void ThemesPage();
	void SongsPage();
	void ListeningPage();
	void FillBibles();
	void FillThemes(const QString &select = QString());
	void Check(QFormLayout *form, const char *key, const QString &label);
	void Number(QFormLayout *form, const char *key, const QString &label, int low, int high, const QString &suffix,
		    const QString &lowest = QString());
	void Choice(QFormLayout *form, const char *key, const QString &label, const QStringList &names);
	void Theme(QFormLayout *form, const char *key, const QString &label);
};

} // namespace Live
