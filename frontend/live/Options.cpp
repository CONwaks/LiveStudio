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

#include "Options.hpp"

#include <OBSApp.hpp>
#include <qt-wrappers.hpp>

#include "moc_Options.cpp"

namespace Live {

static constexpr const char *kSection = "LiveStudio";

Options &Options::Get()
{
	static Options options;
	return options;
}

Options::Options()
{
	config_t *config = App()->GetUserConfig();
	for (const auto &[key, value] : std::initializer_list<std::pair<const char *, int>>{
		     {"VerseMode", 1},    /* suggest */
		     {"SongMode", 1},     /* suggest */
		     {"VerseSure", 75},   /* percent */
		     {"SongSure", 68},    /* percent */
		     {"HoldSeconds", 4},  /* between automatic changes */
		     {"VersesPerSlide", 0}, /* 0: the whole passage */
		     {"SongLines", 4},
	     }) {
		config_set_default_int(config, kSection, key, value);
	}
	for (const auto &[key, value] : std::initializer_list<std::pair<const char *, bool>>{
		     {"VerseNumbers", true},
		     {"BibleName", true},
		     {"VoiceCommands", true},
		     {"KeepTranscripts", true},
		     {"TranscriptTimes", true},
		     {"ShowOnClick", false},
		     {"SongFollow", true},
		     {"SongCredit", true},
		     {"SongPartName", false},
	     }) {
		config_set_default_bool(config, kSection, key, value);
	}
}

int Options::Int(const char *key) const
{
	return int(config_get_int(App()->GetUserConfig(), kSection, key));
}

bool Options::Bool(const char *key) const
{
	return config_get_bool(App()->GetUserConfig(), kSection, key);
}

QString Options::Text(const char *key) const
{
	return QT_UTF8(config_get_string(App()->GetUserConfig(), kSection, key));
}

void Options::SetInt(const char *key, int value)
{
	if (Int(key) != value) {
		config_set_int(App()->GetUserConfig(), kSection, key, value);
		emit Changed(key);
	}
}

void Options::SetBool(const char *key, bool value)
{
	if (Bool(key) != value) {
		config_set_bool(App()->GetUserConfig(), kSection, key, value);
		emit Changed(key);
	}
}

void Options::SetText(const char *key, const QString &value)
{
	if (Text(key) != value) {
		config_set_string(App()->GetUserConfig(), kSection, key, QT_TO_UTF8(value));
		emit Changed(key);
	}
}

} // namespace Live
