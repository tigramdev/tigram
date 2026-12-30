#pragma once

#include "settings/settings_common.h"
#include "settings/settings_common_session.h"

namespace Window {
class SessionController;
} // namespace Window

namespace Settings {

class TiGramChatList : public Section<TiGramChatList> {
public:
	TiGramChatList(QWidget *parent, not_null<Window::SessionController*> controller);
	[[nodiscard]] rpl::producer<QString> title() override;
private:
	void setupContent();
};

class TiGramTopBar : public Section<TiGramTopBar> {
public:
	TiGramTopBar(QWidget *parent, not_null<Window::SessionController*> controller);
	[[nodiscard]] rpl::producer<QString> title() override;
private:
	void setupContent();
};

class TiGramSidebar : public Section<TiGramSidebar> {
public:
	TiGramSidebar(QWidget *parent, not_null<Window::SessionController*> controller);
	[[nodiscard]] rpl::producer<QString> title() override;
private:
	void setupContent();
};

class TiGramWallpapers : public Section<TiGramWallpapers> {
public:
	TiGramWallpapers(QWidget *parent, not_null<Window::SessionController*> controller);
	[[nodiscard]] rpl::producer<QString> title() override;
private:
	void setupContent();
};

class TiGramModeration : public Section<TiGramModeration> {
public:
	TiGramModeration(QWidget *parent, not_null<Window::SessionController*> controller);
	[[nodiscard]] rpl::producer<QString> title() override;
private:
	void setupContent();
};

class TiGramMediaNotify : public Section<TiGramMediaNotify> {
public:
	TiGramMediaNotify(QWidget *parent, not_null<Window::SessionController*> controller);
	[[nodiscard]] rpl::producer<QString> title() override;
private:
	void setupContent();
};

class TiGramDevelopers : public Section<TiGramDevelopers> {
public:
	TiGramDevelopers(QWidget *parent, not_null<Window::SessionController*> controller);
	[[nodiscard]] rpl::producer<QString> title() override;
private:
	void setupContent();
};

class TiGramLinks : public Section<TiGramLinks> {
public:
	TiGramLinks(QWidget *parent, not_null<Window::SessionController*> controller);
	[[nodiscard]] rpl::producer<QString> title() override;
private:
	void setupContent();
};

class TiGramAdvanced : public Section<TiGramAdvanced> {
public:
	TiGramAdvanced(QWidget *parent, not_null<Window::SessionController*> controller);
	[[nodiscard]] rpl::producer<QString> title() override;
private:
	void setupContent();
};

} // namespace Settings
