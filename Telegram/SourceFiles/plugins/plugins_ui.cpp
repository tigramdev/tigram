/*
This file is part of MakuGram Unified (MakuGram + AyuGram + Plugins).
*/
#include "plugins/plugins_ui.h"

#include "api/api_sending.h"
#include "apiwrap.h"
#include "boxes/share_box.h"
#include "core/file_utilities.h"
#include "data/data_chat_participant_status.h"
#include "data/data_document.h"
#include "data/data_document_media.h"
#include "data/data_file_origin.h"
#include "data/data_session.h"
#include "data/data_thread.h"
#include "data/data_user.h"
#include "data/stickers/data_stickers.h"
#include "data/stickers/data_stickers_set.h"
#include "main/main_session.h"
#include "main/session/session_show.h"
#include "makugram/makugram_lang.h"
#include "plugins/plugins_manager.h"
#include "storage/localimageloader.h"
#include "storage/storage_media_prepare.h"
#include "ui/boxes/confirm_box.h"
#include "ui/chat/attach/attach_prepare.h"
#include "ui/image/image.h"
#include "ui/layers/generic_box.h"
#include "ui/painter.h"
#include "ui/text/text_utilities.h"
#include "ui/toast/toast.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/checkbox.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/slide_wrap.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"

#include "styles/style_boxes.h"
#include "styles/style_chat_helpers.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>
#include <QtCore/QUrl>
#include <QtGui/QDesktopServices>
#include <QtGui/QFontDatabase>
#include <QtGui/QPainterPath>
#include <QtGui/QPixmap>
#include <QtGui/QSyntaxHighlighter>
#include <QtGui/QTextCharFormat>
#include <QtWidgets/QPlainTextEdit>
#include <algorithm>
#include <memory>
#include <vector>

namespace Plugins {
namespace {

class PythonHighlighter final : public QSyntaxHighlighter {
public:
	explicit PythonHighlighter(QTextDocument *parent)
	: QSyntaxHighlighter(parent) {
		QTextCharFormat kw;
		kw.setForeground(QColor(u"#c678dd"_q));
		kw.setFontWeight(QFont::Bold);
		const QStringList keywords = {
			u"False"_q, u"None"_q, u"True"_q, u"and"_q, u"as"_q, u"assert"_q,
			u"async"_q, u"await"_q, u"break"_q, u"class"_q, u"continue"_q,
			u"def"_q, u"del"_q, u"elif"_q, u"else"_q, u"except"_q, u"finally"_q,
			u"for"_q, u"from"_q, u"global"_q, u"if"_q, u"import"_q, u"in"_q,
			u"is"_q, u"lambda"_q, u"nonlocal"_q, u"not"_q, u"or"_q, u"pass"_q,
			u"raise"_q, u"return"_q, u"try"_q, u"while"_q, u"with"_q, u"yield"_q,
		};
		for (const auto &k : keywords) {
			_rules.push_back({ QRegularExpression(u"\\b%1\\b"_q.arg(k)), kw });
		}

		QTextCharFormat dunder;
		dunder.setForeground(QColor(u"#e5c07b"_q));
		_rules.push_back({ QRegularExpression(u"\\b__[a-zA-Z0-9_]+__\\b"_q), dunder });
		_rules.push_back({ QRegularExpression(u"\\b(self|cls)\\b"_q), dunder });

		QTextCharFormat fnName;
		fnName.setForeground(QColor(u"#61afef"_q));
		_rules.push_back({ QRegularExpression(u"(?<=\\bdef\\s)[A-Za-z_][A-Za-z0-9_]*"_q), fnName });
		_rules.push_back({ QRegularExpression(u"(?<=\\bclass\\s)[A-Za-z_][A-Za-z0-9_]*"_q), dunder });

		QTextCharFormat num;
		num.setForeground(QColor(u"#d19a66"_q));
		_rules.push_back({ QRegularExpression(u"\\b[0-9]+(\\.[0-9]+)?\\b"_q), num });

		QTextCharFormat deco;
		deco.setForeground(QColor(u"#56b6c2"_q));
		_rules.push_back({ QRegularExpression(u"@[_A-Za-z][_A-Za-z0-9\\.]*"_q), deco });

		QTextCharFormat str;
		str.setForeground(QColor(u"#98c379"_q));
		_rules.push_back({ QRegularExpression(u"\"(?:\\\\.|[^\"\\\\])*\""_q), str });
		_rules.push_back({ QRegularExpression(u"'(?:\\\\.|[^'\\\\])*'"_q), str });

		QTextCharFormat comment;
		comment.setForeground(QColor(u"#7f848e"_q));
		comment.setFontItalic(true);
		_rules.push_back({ QRegularExpression(u"#[^\\n]*"_q), comment });
	}

protected:
	void highlightBlock(const QString &text) override {
		for (const auto &rule : _rules) {
			auto it = rule.pattern.globalMatch(text);
			while (it.hasNext()) {
				const auto m = it.next();
				setFormat(m.capturedStart(), m.capturedLength(), rule.format);
			}
		}
	}

private:
	struct Rule {
		QRegularExpression pattern;
		QTextCharFormat format;
	};
	std::vector<Rule> _rules;
};

[[nodiscard]] QString EscapePySingleLineString(const QString &s) {
	auto out = s;
	out.replace('\\', u"\\\\"_q);
	out.replace('"', u"\\\""_q);
	out.replace('\r', QString());
	out.replace('\n', u"\\n"_q);
	return out;
}

[[nodiscard]] QString UpsertPyMetadata(
		QString code,
		const QString &key,
		const QString &value) {
	const auto escaped = EscapePySingleLineString(value);
	const auto line = QStringLiteral("%1 = \"%2\"").arg(key, escaped);
	const QRegularExpression re(
		QStringLiteral("^([ \\t]*%1\\s*=\\s*)(?:['\"][^'\"]*['\"])(.*)$").arg(key),
		QRegularExpression::MultilineOption);
	const auto m = re.match(code);
	if (m.hasMatch()) {
		code.replace(
			m.capturedStart(),
			m.capturedLength(),
			m.captured(1) + QStringLiteral("\"%1\"").arg(escaped) + m.captured(2));
		return code;
	}
	if (value.isEmpty()) {
		return code;
	}
	if (!code.isEmpty() && !code.startsWith('\n')) {
		return line + '\n' + code;
	}
	return line + code;
}

[[nodiscard]] QString ReadPyMetadata(const QString &code, const QString &key) {
	const QRegularExpression re(
		QStringLiteral("^\\s*%1\\s*=\\s*['\"]([^'\"]*)['\"]").arg(key),
		QRegularExpression::MultilineOption);
	const auto m = re.match(code);
	return m.hasMatch() ? m.captured(1).replace(u"\\n"_q, u"\n"_q).trimmed() : QString();
}

} // namespace

void SharePluginFile(
	not_null<Window::SessionController*> controller,
	const PluginInfo &info);
void ShowEditPluginBox(
	not_null<Window::SessionController*> controller,
	const PluginInfo &info);

bool IsPluginFilename(const QString &filename) {
	const auto lower = filename.trimmed().toLower();
	return lower.endsWith(u".plugin"_q) || lower.endsWith(u".py"_q);
}

void OpenPluginsFolder() {
	const auto dir = Manager::instance().pluginsDir();
	QDir().mkpath(dir);
	QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

void OpenPluginFileDialog(not_null<Window::SessionController*> controller) {
	const auto weak = base::make_weak(controller);
	FileDialog::GetOpenPath(
		QPointer<QWidget>(controller->window().widget()),
		MakuGram::Tr::Get(
			QString::fromUtf8("Открыть файл плагина"),
			u"Open Plugin File"_q),
		u"Telegram Plugins (*.plugin *.py);;All files (*.*)"_q,
		[weak](FileDialog::OpenResult &&result) {
			if (result.paths.isEmpty()) {
				return;
			}
			if (const auto strong = weak.get()) {
				ShowInstallPluginBox(strong, result.paths.front());
			}
		});
}

void ShowInstallPluginBox(
		not_null<Window::SessionController*> controller,
		const QString &filePath) {
	const auto info = Manager::instance().parseMetadata(filePath);
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setWidth(st::boxWideWidth);
		box->setTitle(MakuGram::Tr::Value(
			QString::fromUtf8("Установка плагина"),
			u"Install Plugin"_q));
		const auto container = box->verticalLayout();

		auto summary = QStringLiteral("%1 v%2\nID: %3").arg(
			info.name,
			info.version,
			info.id);
		if (!info.author.isEmpty()) {
			summary += QStringLiteral("\nAuthor: %1").arg(info.author);
		}
		if (!info.description.isEmpty()) {
			summary += QStringLiteral("\n\n%1").arg(info.description);
		}
		if (!info.requirements.isEmpty()) {
			summary += QStringLiteral("\n\nRequirements: %1").arg(
				info.requirements.join(u", "_q));
		}
		container->add(
			object_ptr<Ui::FlatLabel>(
				container,
				rpl::single(summary),
				st::boxLabel),
			st::boxRowPadding);

		QFile f(filePath);
		if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
			QStringList preview;
			int lines = 0;
			while (!f.atEnd() && lines < 40) {
				preview.push_back(QString::fromUtf8(f.readLine()).trimmed());
				++lines;
			}
			if (!preview.isEmpty()) {
				Ui::AddSkip(container, st::defaultVerticalListSkip);
				const auto expanded = std::make_shared<bool>(false);
				const auto toggleLabel = std::make_shared<rpl::event_stream<QString>>();
				const auto makeLabel = [](bool open) {
					return open
						? MakuGram::Tr::Get(
							QString::fromUtf8("▼ Предпросмотр файла (свернуть)"),
							u"▼ Source Preview (collapse)"_q)
						: MakuGram::Tr::Get(
							QString::fromUtf8("▶ Предпросмотр файла (развернуть)"),
							u"▶ Source Preview (expand)"_q);
				};
				const auto toggleBtn = container->add(
					object_ptr<Ui::SettingsButton>(
						container,
						rpl::single(makeLabel(false)) | rpl::then(toggleLabel->events()),
						st::settingsButtonNoIcon));
				const auto previewWrap = container->add(
					object_ptr<Ui::SlideWrap<Ui::FlatLabel>>(
						container,
						object_ptr<Ui::FlatLabel>(
							container,
							rpl::single(preview.join('\n')),
							st::boxDividerLabel),
						st::boxRowPadding))->setDuration(0);
				previewWrap->toggle(false, anim::type::instant);
				toggleBtn->setClickedCallback([=] {
					*expanded = !*expanded;
					toggleLabel->fire_copy(makeLabel(*expanded));
					previewWrap->toggle(*expanded, anim::type::normal);
				});
			}
		}

		Ui::AddSkip(container, st::defaultVerticalListSkip);
		const auto openBtn = container->add(
			object_ptr<Ui::SettingsButton>(
				container,
				MakuGram::Tr::Value(
					QString::fromUtf8("Открыть файл плагина"),
					u"Open File"_q),
				st::settingsButtonNoIcon));
		openBtn->setClickedCallback([=] { File::Launch(filePath); });

		if (!info.error.isEmpty()) {
			container->add(
				object_ptr<Ui::FlatLabel>(
					container,
					rpl::single(info.error),
					st::boxLabel),
				st::boxRowPadding);
		}

		box->addButton(
			MakuGram::Tr::Value(
				QString::fromUtf8("Установить"),
				u"Install"_q),
			[=] {
				QString err;
				if (Manager::instance().installPluginFile(filePath, true, &err)) {
					Ui::Toast::Show(MakuGram::Tr::Get(
						QString::fromUtf8("Плагин установлен: "),
						u"Plugin installed: "_q) + info.name);
					box->closeBox();
				} else {
					Ui::Toast::Show(err.isEmpty()
						? u"Install failed"_q
						: err);
				}
			});
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

void ShowPluginInfoBox(
		not_null<Window::SessionController*> controller,
		const PluginInfo &info) {
	const auto hasSettings = !Manager::instance().pluginSettings(info.id).empty();
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(info.name));
		const auto container = box->verticalLayout();

		auto meta = QStringLiteral("v%1").arg(info.version.isEmpty() ? u"1.0"_q : info.version);
		if (!info.author.isEmpty()) {
			meta += u" • "_q + info.author;
		}
		meta += u" • ID: "_q + info.id;
		const auto baseName = QFileInfo(info.filePath).fileName();
		if (!baseName.isEmpty()) {
			meta += u"\n"_q + baseName;
		}
		container->add(
			object_ptr<Ui::FlatLabel>(
				container,
				rpl::single(meta),
				st::boxDividerLabel),
			st::boxRowPadding);

		Ui::AddSkip(container, st::defaultVerticalListSkip);
		container->add(
			object_ptr<Ui::FlatLabel>(
				container,
				rpl::single(info.description.trimmed().isEmpty()
					? MakuGram::Tr::Get(QString::fromUtf8("Описание отсутствует."), u"No description."_q)
					: info.description.trimmed()),
				st::boxLabel),
			st::boxRowPadding);

		if (!info.error.isEmpty()) {
			Ui::AddSkip(container, st::defaultVerticalListSkip);
			container->add(
				object_ptr<Ui::FlatLabel>(
					container,
					rpl::single(QString::fromUtf8("Ошибка: ") + info.error),
					st::boxDividerLabel),
				st::boxRowPadding);
		}

		Ui::AddSkip(container, st::defaultVerticalListSkip);
		Ui::AddDivider(container);

		const auto enabledBtn = container->add(
			object_ptr<Ui::SettingsButton>(
				container,
				MakuGram::Tr::Value(QString::fromUtf8("Включён"), u"Enabled"_q),
				st::settingsButtonNoIcon));
		enabledBtn->toggleOn(rpl::single(info.enabled));
		enabledBtn->toggledChanges(
		) | rpl::on_next([=](bool checked) {
			Manager::instance().setPluginEnabled(info.id, checked);
		}, enabledBtn->lifetime());

		if (hasSettings) {
			const auto settingsBtn = container->add(
				object_ptr<Ui::SettingsButton>(
					container,
					MakuGram::Tr::Value(QString::fromUtf8("Настройки плагина"), u"Plugin settings"_q),
					st::settingsButton));
			settingsBtn->setClickedCallback([=] {
				box->closeBox();
				ShowPluginSettingsBox(controller, info.id, info.name);
			});
		}

		const auto logsBtn = container->add(
			object_ptr<Ui::SettingsButton>(
				container,
				MakuGram::Tr::Value(QString::fromUtf8("Логи"), u"Logs"_q),
				st::settingsButtonNoIcon));
		logsBtn->setClickedCallback([=] {
			ShowPluginLogsBox(controller, info.id, info.name);
		});

		const auto editBtn = container->add(
			object_ptr<Ui::SettingsButton>(
				container,
				MakuGram::Tr::Value(QString::fromUtf8("Редактировать плагин"), u"Edit plugin"_q),
				st::settingsButton));
		editBtn->setClickedCallback([=] {
			box->closeBox();
			ShowEditPluginBox(controller, info);
		});

		const auto shareBtn = container->add(
			object_ptr<Ui::SettingsButton>(
				container,
				MakuGram::Tr::Value(QString::fromUtf8("Поделиться плагином"), u"Share plugin"_q),
				st::settingsButton));
		shareBtn->setClickedCallback([=] {
			SharePluginFile(controller, info);
		});

		const auto openBtn = container->add(
			object_ptr<Ui::SettingsButton>(
				container,
				MakuGram::Tr::Value(QString::fromUtf8("Открыть файл плагина"), u"Open plugin file"_q),
				st::settingsButtonNoIcon));
		openBtn->setClickedCallback([=] {
			File::Launch(info.filePath);
		});

		const auto folderBtn = container->add(
			object_ptr<Ui::SettingsButton>(
				container,
				MakuGram::Tr::Value(QString::fromUtf8("Показать в папке"), u"Show in folder"_q),
				st::settingsButtonNoIcon));
		folderBtn->setClickedCallback([=] {
			File::ShowInFolder(info.filePath);
		});

		box->addLeftButton(
			MakuGram::Tr::Value(QString::fromUtf8("Удалить"), u"Delete"_q),
			[=] {
				controller->show(Ui::MakeConfirmBox({
					.text = rpl::single(MakuGram::Tr::Get(
						QString::fromUtf8("Удалить плагин «%1»?"),
						u"Delete plugin \"%1\"?"_q).arg(info.name)),
					.confirmed = [=](Fn<void()> &&close) {
						Manager::instance().deletePlugin(info.id);
						close();
						box->closeBox();
					},
				}));
			});
		box->addButton(tr::lng_close(), [=] { box->closeBox(); });
	}));
}

void ShowPluginSettingsBox(
		not_null<Window::SessionController*> controller,
		const QString &pluginId,
		const QString &pluginName) {
	const auto schema = Manager::instance().pluginSettings(pluginId);
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(pluginName));
		const auto container = box->verticalLayout();
		if (schema.empty()) {
			auto isEnabled = false;
			for (const auto &info : Manager::instance().plugins()) {
				if (info.id == pluginId) {
					isEnabled = info.enabled;
					break;
				}
			}
			const auto msg = !Manager::instance().isPythonRuntimeAvailable()
				? MakuGram::Tr::Get(
					QString::fromUtf8("Python-рантайм не подключён в этой сборке."),
					u"Python runtime is not enabled in this build."_q)
				: (!isEnabled
					? MakuGram::Tr::Get(
						QString::fromUtf8("Включите плагин, чтобы загрузить его настройки."),
						u"Enable this plugin to load its settings."_q)
					: MakuGram::Tr::Get(
						QString::fromUtf8("У этого плагина нет настроек."),
						u"This plugin has no settings."_q));
			container->add(
				object_ptr<Ui::FlatLabel>(
					container,
					rpl::single(msg),
					st::boxLabel),
				st::boxRowPadding);
		}

		for (const auto &item : schema) {
			if (item.type == u"header"_q) {
				Ui::AddSubsectionTitle(container, rpl::single(item.text));
			} else if (item.type == u"divider"_q) {
				if (item.text.isEmpty()) {
					Ui::AddDivider(container);
				} else {
					Ui::AddDividerText(container, rpl::single(item.text));
				}
			} else if (item.type == u"switch"_q) {
				const auto btn = container->add(
					object_ptr<Ui::SettingsButton>(
						container,
						rpl::single(item.text),
						st::settingsButtonNoIcon));
				btn->toggleOn(rpl::single(item.boolValue));
				btn->toggledChanges(
				) | rpl::on_next([=](bool value) {
					Manager::instance().setPluginSetting(pluginId, item.key, value);
				}, btn->lifetime());
				if (!item.subtext.isEmpty()) {
					Ui::AddDividerText(container, rpl::single(item.subtext));
				}
			} else if (item.type == u"input"_q || item.type == u"edit_text"_q) {
				if (!item.text.isEmpty()) {
					Ui::AddSubsectionTitle(container, rpl::single(item.text));
				}
				const auto field = container->add(
					object_ptr<Ui::InputField>(
						container,
						st::defaultInputField,
						rpl::single(item.hint.isEmpty() ? item.subtext : item.hint),
						item.stringValue),
					st::boxRowPadding);
				field->setMaxLength(item.maxLength);
				field->changes(
				) | rpl::on_next([=] {
					Manager::instance().setPluginSetting(
						pluginId,
						item.key,
						field->getLastText());
				}, field->lifetime());
			} else if (item.type == u"selector"_q) {
				const auto currentLabel = (item.intValue >= 0 && item.intValue < item.items.size())
					? item.items[item.intValue]
					: QString();
				const auto btn = container->add(
					object_ptr<Ui::SettingsButton>(
						container,
						rpl::single(item.text + (currentLabel.isEmpty() ? QString() : (u": "_q + currentLabel))),
						st::settingsButtonNoIcon));
				btn->setClickedCallback([=] {
					controller->show(Box([=](not_null<Ui::GenericBox*> pick) {
						pick->setTitle(rpl::single(item.text));
						const auto group = std::make_shared<Ui::RadiobuttonGroup>(
							item.intValue);
						for (int i = 0; i < item.items.size(); ++i) {
							pick->verticalLayout()->add(
								object_ptr<Ui::Radiobutton>(
									pick->verticalLayout(),
									group,
									i,
									item.items[i],
									st::defaultBoxCheckbox),
								st::boxRowPadding);
						}
						group->setChangedCallback([=](int value) {
							Manager::instance().setPluginSetting(
								pluginId,
								item.key,
								value);
							pick->closeBox();
						});
						pick->addButton(tr::lng_close(), [=] { pick->closeBox(); });
					}));
				});
			} else if (item.type == u"text"_q) {
				const auto btn = container->add(
					object_ptr<Ui::SettingsButton>(
						container,
						rpl::single(item.text),
						item.red
							? st::settingsAttentionButton
							: item.accent
							? st::settingsButtonActive
							: st::settingsButtonNoIcon));
				btn->setClickedCallback([=] {
					Manager::instance().triggerSettingClick(pluginId, item.index);
				});
			}
		}
		box->addButton(tr::lng_close(), [=] { box->closeBox(); });
	}));
}

void ShowPluginLogsBox(
		not_null<Window::SessionController*> controller,
		const QString &pluginId,
		const QString &pluginName) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(pluginName + u" — Logs"_q));
		const auto logs = Manager::instance().pluginLogs(pluginId);
		const auto text = logs.isEmpty()
			? MakuGram::Tr::Get(QString::fromUtf8("Лог пуст."), u"No log entries."_q)
			: logs.join('\n');
		box->verticalLayout()->add(
			object_ptr<Ui::FlatLabel>(
				box->verticalLayout(),
				rpl::single(text),
				st::boxDividerLabel),
			st::boxRowPadding);
		box->addLeftButton(
			MakuGram::Tr::Value(QString::fromUtf8("Очистить"), u"Clear"_q),
			[=] {
				Manager::instance().clearPluginLogs(pluginId);
				box->closeBox();
			});
		box->addButton(tr::lng_close(), [=] { box->closeBox(); });
	}));
}

void SharePluginFile(
		not_null<Window::SessionController*> controller,
		const PluginInfo &info) {
	if (info.filePath.isEmpty() || !QFileInfo::exists(info.filePath)) {
		Ui::Toast::Show(MakuGram::Tr::Get(
			QString::fromUtf8("Файл плагина не найден"),
			u"Plugin file not found"_q));
		return;
	}
	const auto session = &controller->session();
	const auto filePath = info.filePath;
	const auto show = Main::MakeSessionShow(controller->uiShow(), session);
	const auto box = std::make_shared<base::weak_qptr<Ui::BoxContent>>();
	const auto sending = std::make_shared<bool>(false);

	auto submitCallback = [=](
			std::vector<not_null<Data::Thread*>> &&result,
			Fn<bool()> checkPaid,
			TextWithTags &&comment,
			Api::SendOptions options,
			Data::ForwardOptions) {
		if (*sending) {
			return;
		}
		if (checkPaid && !checkPaid()) {
			return;
		}
		*sending = true;
		auto &api = session->api();
		for (const auto &thread : result) {
			auto action = Api::SendAction(thread, options);
			action.clearDraft = false;
			if (!comment.empty()) {
				auto msg = Api::MessageToSend(action);
				msg.textWithTags = comment;
				api.sendMessage(std::move(msg));
			}
			auto list = Storage::PrepareMediaList(
				QStringList{ filePath },
				st::sendMediaPreviewSize,
				session->premium());
			if (!list.files.empty()) {
				api.sendFiles(
					std::move(list),
					SendMediaType::File,
					nullptr,
					std::move(action));
			}
		}
		if (*box) {
			(*box)->closeBox();
		}
		show->showToast(tr::lng_share_done(tr::now));
	};

	auto filterCallback = [](not_null<Data::Thread*> thread) {
		if (const auto user = thread->peer()->asUser()) {
			if (user->canSendIgnoreMoneyRestrictions()) {
				return true;
			}
		}
		return Data::CanSend(thread, ChatRestriction::SendFiles);
	};

	*box = controller->show(
		Box<ShareBox>(ShareBox::Descriptor{
			.session = session,
			.copyCallback = [=] {
				TextUtilities::SetClipboardText({ filePath });
				show->showToast(MakuGram::Tr::Get(
					QString::fromUtf8("Путь к файлу скопирован"),
					u"File path copied"_q));
			},
			.submitCallback = std::move(submitCallback),
			.filterCallback = std::move(filterCallback),
			.copyLinkText = MakuGram::Tr::Value(
				QString::fromUtf8("Копировать путь"),
				u"Copy path"_q),
			.titleOverride = MakuGram::Tr::Value(
				QString::fromUtf8("Поделиться плагином"),
				u"Share Plugin"_q),
		}),
		Ui::LayerOption::KeepOther);
}

void ShowEditPluginBox(
		not_null<Window::SessionController*> controller,
		const PluginInfo &info) {
	if (info.filePath.isEmpty() || !QFileInfo::exists(info.filePath)) {
		Ui::Toast::Show(MakuGram::Tr::Get(
			QString::fromUtf8("Файл плагина не найден"),
			u"Plugin file not found"_q));
		return;
	}
	QFile f(info.filePath);
	if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
		Ui::Toast::Show(MakuGram::Tr::Get(
			QString::fromUtf8("Не удалось открыть файл плагина"),
			u"Cannot open plugin file"_q));
		return;
	}
	const auto initialCode = QString::fromUtf8(f.readAll());
	f.close();

	const auto initialName = ReadPyMetadata(initialCode, u"__name__"_q).isEmpty()
		? info.name
		: ReadPyMetadata(initialCode, u"__name__"_q);
	const auto initialVer = ReadPyMetadata(initialCode, u"__version__"_q).isEmpty()
		? info.version
		: ReadPyMetadata(initialCode, u"__version__"_q);
	const auto initialDesc = ReadPyMetadata(initialCode, u"__description__"_q).isEmpty()
		? info.description
		: ReadPyMetadata(initialCode, u"__description__"_q);
	const auto initialIcon = ReadPyMetadata(initialCode, u"__icon__"_q).isEmpty()
		? info.icon
		: ReadPyMetadata(initialCode, u"__icon__"_q);

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setWidth(style::ConvertScale(820));
		box->setTitle(rpl::single(MakuGram::Tr::Get(
			QString::fromUtf8("Редактировать: "),
			u"Edit: "_q) + initialName));

		const auto iconSpec = std::make_shared<QString>(initialIcon);
		const auto root = box->verticalLayout()->add(
			object_ptr<Ui::RpWidget>(box->verticalLayout()));
		root->setMinimumHeight(style::ConvertScale(540));

		// Left column: avatar preview + pickers + metadata fields.
		const auto leftPanel = Ui::CreateChild<Ui::VerticalLayout>(root);
		const auto preview = leftPanel->add(
			object_ptr<Ui::RpWidget>(leftPanel));
		preview->setMinimumHeight(style::ConvertScale(78));
		const auto cachedPm = std::make_shared<QPixmap>();
		const auto reloadPreview = [=] {
			*cachedPm = QPixmap();
			if (!iconSpec->isEmpty() && QFile::exists(*iconSpec)) {
				*cachedPm = QPixmap(*iconSpec);
			}
			preview->update();
		};
		preview->paintRequest() | rpl::on_next([=] {
			auto p = QPainter(preview);
			auto hq = PainterHighQualityEnabler(p);
			const auto sz = style::ConvertScale(64);
			const auto r = QRect((preview->width() - sz) / 2, style::ConvertScale(6), sz, sz);
			p.setPen(QPen(st::windowBgRipple->c, 1.5));
			p.setBrush(st::windowBgOver);
			p.drawRoundedRect(r, style::ConvertScale(14), style::ConvertScale(14));
			if (!cachedPm->isNull()) {
				p.save();
				QPainterPath clip;
				clip.addRoundedRect(QRectF(r), style::ConvertScale(14), style::ConvertScale(14));
				p.setClipPath(clip);
				p.drawPixmap(r, cachedPm->scaled(r.size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
				p.restore();
			} else if (!iconSpec->isEmpty()) {
				auto font = st::semiboldFont->f;
				font.setPixelSize(style::ConvertScale(iconSpec->size() <= 4 ? 30 : 12));
				p.setFont(font);
				p.setPen(st::windowBoldFg);
				p.drawText(r, Qt::AlignCenter | Qt::TextWordWrap, iconSpec->size() <= 4 ? *iconSpec : u"TG"_q);
			} else {
				auto font = st::semiboldFont->f;
				font.setPixelSize(style::ConvertScale(26));
				p.setFont(font);
				p.setPen(st::windowSubTextFg);
				p.drawText(r, Qt::AlignCenter, initialName.left(1).toUpper());
			}
		}, preview->lifetime());
		reloadPreview();

		const auto pickLocalBtn = leftPanel->add(
			object_ptr<Ui::SettingsButton>(
				leftPanel,
				MakuGram::Tr::Value(
					QString::fromUtf8("Картинка / GIF с ПК"),
					u"Image / GIF from PC"_q),
				st::settingsButtonNoIcon));
		const auto pickTgBtn = leftPanel->add(
			object_ptr<Ui::SettingsButton>(
				leftPanel,
				MakuGram::Tr::Value(
					QString::fromUtf8("GIF / стикер из Telegram"),
					u"GIF / sticker from Telegram"_q),
				st::settingsButtonNoIcon));
		const auto resetIconBtn = leftPanel->add(
			object_ptr<Ui::SettingsButton>(
				leftPanel,
				MakuGram::Tr::Value(
					QString::fromUtf8("Сбросить аватарку"),
					u"Clear avatar"_q),
				st::settingsButtonNoIcon));

		const auto emojiField = leftPanel->add(
			object_ptr<Ui::InputField>(
				leftPanel,
				st::defaultInputField,
				MakuGram::Tr::Value(
					QString::fromUtf8("Эмодзи / Премиум-эмодзи / путь"),
					u"Emoji / Premium emoji / path"_q),
				initialIcon),
			style::margins(style::ConvertScale(12), style::ConvertScale(6), style::ConvertScale(12), style::ConvertScale(4)));
		emojiField->changes() | rpl::on_next([=] {
			*iconSpec = emojiField->getLastText().trimmed();
			reloadPreview();
		}, emojiField->lifetime());

		pickLocalBtn->setClickedCallback([=] {
			const auto weakBox = QPointer<Ui::GenericBox>(box);
			FileDialog::GetOpenPath(
				QPointer<QWidget>(controller->window().widget()),
				MakuGram::Tr::Get(
					QString::fromUtf8("Выбрать аватарку плагина"),
					u"Choose plugin avatar"_q),
				u"Images & GIF (*.png *.jpg *.jpeg *.webp *.gif);;All files (*.*)"_q,
				[=](FileDialog::OpenResult &&res) {
					if (!weakBox || res.paths.isEmpty()) {
						return;
					}
					const auto path = res.paths.front();
					*iconSpec = path;
					emojiField->setText(path);
					reloadPreview();
				});
		});

		pickTgBtn->setClickedCallback([=] {
			const auto session = &controller->session();
			const auto &savedGifs = session->data().stickers().savedGifs();
			const auto &sets = session->data().stickers().sets();
			struct PickEntry {
				DocumentData *doc = nullptr;
				QString label;
				QString iconValue;
			};
			std::vector<PickEntry> entries;
			int gifIdx = 0;
			for (const auto &doc : savedGifs) {
				if (entries.size() >= 60) break;
				entries.push_back({ doc, u"GIF #%1"_q.arg(++gifIdx), QString() });
			}
			for (const auto &[setId, setPtr] : sets) {
				if (entries.size() >= 180) break;
				if (!setPtr || setPtr->shortName.isEmpty() || setPtr->stickers.isEmpty()) {
					continue;
				}
				const auto count = std::min(int(setPtr->stickers.size()), 8);
				for (int i = 0; i < count && entries.size() < 180; ++i) {
					const auto doc = setPtr->stickers[i];
					if (!doc) continue;
					const auto alt = doc->sticker() ? doc->sticker()->alt : QString();
					entries.push_back({
						doc,
						u"%1 %2 #%3"_q.arg(alt, setPtr->title).arg(i + 1).trimmed(),
						setPtr->shortName + '/' + QString::number(i),
					});
				}
			}
			if (entries.empty()) {
				Ui::Toast::Show(MakuGram::Tr::Get(
					QString::fromUtf8("Нет сохранённых GIF или стикеров"),
					u"No saved GIFs or stickers found"_q));
				return;
			}
			controller->show(Box([=](not_null<Ui::GenericBox*> pickBox) {
				pickBox->setTitle(MakuGram::Tr::Value(
					QString::fromUtf8("Выберите GIF / стикер"),
					u"Choose GIF / sticker"_q));
				const auto list = pickBox->verticalLayout();
				for (const auto &ent : entries) {
					const auto btn = list->add(
						object_ptr<Ui::SettingsButton>(
							list,
							rpl::single(ent.label),
							st::settingsButtonNoIcon));
					btn->setClickedCallback([=] {
						QString chosen = ent.iconValue;
						if (chosen.isEmpty() && ent.doc) {
							const auto iconsDir = Manager::instance().pluginsDir() + u"/.icons"_q;
							QDir().mkpath(iconsDir);
							const auto media = ent.doc->createMediaView();
							const auto ext = ent.doc->isGifv() ? u"gif"_q : u"png"_q;
							const auto outPath = iconsDir + u"/tg_%1.%2"_q.arg(ent.doc->id).arg(ext);
							if (media && !media->bytes().isEmpty()) {
								QFile out(outPath);
								if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
									out.write(media->bytes());
									chosen = outPath;
								}
							} else if (media && media->thumbnail()) {
								const auto img = media->thumbnail()->original();
								if (!img.isNull() && img.save(outPath, "PNG")) {
									chosen = outPath;
								}
							}
						}
						if (chosen.isEmpty()) {
							Ui::Toast::Show(MakuGram::Tr::Get(
								QString::fromUtf8("Элемент ещё не загружен в кэш Telegram"),
								u"Item is not cached locally yet"_q));
							return;
						}
						*iconSpec = chosen;
						emojiField->setText(chosen);
						reloadPreview();
						pickBox->closeBox();
					});
				}
				pickBox->addButton(tr::lng_cancel(), [=] { pickBox->closeBox(); });
			}), Ui::LayerOption::KeepOther);
		});

		resetIconBtn->setClickedCallback([=] {
			*iconSpec = QString();
			emojiField->setText(QString());
			reloadPreview();
		});

		Ui::AddSkip(leftPanel, st::defaultVerticalListSkip);
		const auto fieldMargins = style::margins(style::ConvertScale(12), style::ConvertScale(4), style::ConvertScale(12), style::ConvertScale(4));
		const auto nameField = leftPanel->add(
			object_ptr<Ui::InputField>(
				leftPanel,
				st::defaultInputField,
				MakuGram::Tr::Value(QString::fromUtf8("Название (__name__)"), u"Name (__name__)"_q),
				initialName),
			fieldMargins);
		const auto verField = leftPanel->add(
			object_ptr<Ui::InputField>(
				leftPanel,
				st::defaultInputField,
				MakuGram::Tr::Value(QString::fromUtf8("Версия (__version__)"), u"Version (__version__)"_q),
				initialVer),
			fieldMargins);
		const auto descField = leftPanel->add(
			object_ptr<Ui::InputField>(
				leftPanel,
				st::defaultInputField,
				Ui::InputField::Mode::MultiLine,
				MakuGram::Tr::Value(QString::fromUtf8("Описание (__description__)"), u"Description (__description__)"_q),
				initialDesc),
			fieldMargins);

		// Right column: Python syntax-highlighted code editor.
		const auto codeHeader = Ui::CreateChild<Ui::FlatLabel>(
			root,
			rpl::single(MakuGram::Tr::Get(
				QString::fromUtf8("Код: "),
				u"Code: "_q) + QFileInfo(info.filePath).fileName()),
			st::boxDividerLabel);
		const auto codeEdit = Ui::CreateChild<QPlainTextEdit>(root);
		auto mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
		mono.setPointSize(10);
		codeEdit->setFont(mono);
		codeEdit->setTabStopDistance(QFontMetricsF(mono).horizontalAdvance(' ') * 4.0);
		codeEdit->setLineWrapMode(QPlainTextEdit::NoWrap);
		codeEdit->setStyleSheet(QStringLiteral(
			"QPlainTextEdit { background-color: %1; color: %2; border: 1px solid %3; border-radius: 8px; padding: 6px; }")
			.arg(st::windowBgOver->c.name(), st::windowFg->c.name(), st::windowBgRipple->c.name()));
		codeEdit->setPlainText(initialCode);
		new PythonHighlighter(codeEdit->document());

		root->sizeValue() | rpl::on_next([=](const QSize &sz) {
			const auto leftW = style::ConvertScale(268);
			const auto gap = style::ConvertScale(12);
			leftPanel->resizeToWidth(leftW);
			leftPanel->moveToLeft(0, 0, sz.width());
			const auto rightX = leftW + gap;
			const auto rightW = std::max(style::ConvertScale(200), sz.width() - rightX - style::ConvertScale(12));
			codeHeader->resizeToWidth(rightW);
			codeHeader->moveToLeft(rightX, style::ConvertScale(4), sz.width());
			const auto editY = codeHeader->y() + codeHeader->height() + style::ConvertScale(6);
			const auto editH = std::max(style::ConvertScale(320), sz.height() - editY - style::ConvertScale(6));
			codeEdit->setGeometry(rightX, editY, rightW, editH);
		}, root->lifetime());

		box->addButton(tr::lng_settings_save(), [=] {
			auto updated = codeEdit->toPlainText();
			updated = UpsertPyMetadata(updated, u"__name__"_q, nameField->getLastText().trimmed());
			updated = UpsertPyMetadata(updated, u"__version__"_q, verField->getLastText().trimmed());
			updated = UpsertPyMetadata(updated, u"__description__"_q, descField->getLastText().trimmed());
			updated = UpsertPyMetadata(updated, u"__icon__"_q, iconSpec->trimmed());

			QSaveFile out(info.filePath);
			if (!out.open(QIODevice::WriteOnly | QIODevice::Text)) {
				Ui::Toast::Show(MakuGram::Tr::Get(
					QString::fromUtf8("Не удалось записать файл"),
					u"Failed to write file"_q));
				return;
			}
			out.write(updated.toUtf8());
			if (!out.commit()) {
				Ui::Toast::Show(MakuGram::Tr::Get(
					QString::fromUtf8("Ошибка сохранения файла"),
					u"Failed to commit file"_q));
				return;
			}
			Manager::instance().reloadAll();
			Ui::Toast::Show(MakuGram::Tr::Get(
				QString::fromUtf8("Плагин сохранён"),
				u"Plugin saved"_q));
			box->closeBox();
		});
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

} // namespace Plugins
