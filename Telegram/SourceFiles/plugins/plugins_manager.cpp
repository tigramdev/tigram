/*
This file is part of MakuGram Unified (MakuGram + AyuGram + Plugins).
*/
#include "plugins/plugins_manager.h"

#include "apiwrap.h"
#include "core/application.h"
#include "core/sandbox.h"
#include "crl/crl_on_main.h"
#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "history/history.h"
#include "main/main_account.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "plugins/settings_plugins.h"
#include "ui/toast/toast.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"
#include "window/window_session_controller_link_info.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QTimer>
#include <QtGui/QClipboard>
#include <QtGui/QGuiApplication>
#include <atomic>

#ifdef DESKTOP_APP_ENABLE_PLUGINS
#pragma push_macro("slots")
#undef slots
#include <pybind11/embed.h>
#include <pybind11/stl.h>
#pragma pop_macro("slots")
namespace py = pybind11;
#endif // DESKTOP_APP_ENABLE_PLUGINS

namespace Plugins {
namespace {

QString SanitizeId(const QString &id) {
	auto out = id.trimmed();
	out.replace(QRegularExpression(u"[^a-zA-Z0-9_.-]+"_q), u"_"_q);
	return out.isEmpty() ? u"plugin"_q : out;
}

PluginInfo ParseMetadataCpp(const QString &filePath) {
	PluginInfo info;
	info.filePath = filePath;
	const auto baseName = QFileInfo(filePath).completeBaseName();
	info.id = baseName;
	info.name = baseName;
	info.version = u"1.0.0"_q;

	QFile file(filePath);
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
		info.error = u"Cannot open file"_q;
		return info;
	}
	const auto text = QString::fromUtf8(file.read(64 * 1024));
	const auto matchStr = [&](const QString &key) -> QString {
		const QRegularExpression re(
			QStringLiteral("^\\s*%1\\s*=\\s*['\"]([^'\"]*)['\"]").arg(key),
			QRegularExpression::MultilineOption);
		const auto m = re.match(text);
		return m.hasMatch() ? m.captured(1).trimmed() : QString();
	};
	if (const auto v = matchStr(u"__id__"_q); !v.isEmpty()) info.id = v;
	if (const auto v = matchStr(u"__name__"_q); !v.isEmpty()) info.name = v;
	if (const auto v = matchStr(u"__description__"_q); !v.isEmpty()) info.description = v;
	if (const auto v = matchStr(u"__author__"_q); !v.isEmpty()) info.author = v;
	if (const auto v = matchStr(u"__version__"_q); !v.isEmpty()) info.version = v;
	if (const auto v = matchStr(u"__min_version__"_q); !v.isEmpty()) info.minVersion = v;
	if (const auto v = matchStr(u"__icon__"_q); !v.isEmpty()) info.icon = v;

	const QRegularExpression reqRe(
		QStringLiteral("^\\s*__requirements__\\s*=\\s*\\[([^\\]]*)\\]"),
		QRegularExpression::MultilineOption);
	if (const auto m = reqRe.match(text); m.hasMatch()) {
		const QRegularExpression itemRe(u"['\"]([^'\"]+)['\"]"_q);
		auto it = itemRe.globalMatch(m.captured(1));
		while (it.hasNext()) {
			info.requirements.push_back(it.next().captured(1));
		}
	}
	return info;
}

QString StateFilePath(const QString &dir) {
	return dir + u"/state.json"_q;
}

QJsonObject LoadStateJson(const QString &dir) {
	QFile f(StateFilePath(dir));
	if (!f.open(QIODevice::ReadOnly)) {
		return QJsonObject{
			{ u"safe_mode"_q, false },
			{ u"enabled"_q, QJsonObject() },
		};
	}
	const auto doc = QJsonDocument::fromJson(f.readAll());
	if (!doc.isObject()) {
		return QJsonObject{
			{ u"safe_mode"_q, false },
			{ u"enabled"_q, QJsonObject() },
		};
	}
	return doc.object();
}

void SaveStateJson(const QString &dir, const QJsonObject &obj) {
	QDir().mkpath(dir);
	QFile f(StateFilePath(dir));
	if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		f.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
	}
}

void ShowHostToast(const QString &text) {
	crl::on_main([=] {
		Ui::Toast::Show(text);
	});
}

thread_local bool g_inPluginSend = false;
std::atomic<bool> gPythonShuttingDown{ false };

Main::Session *ActiveSession() {
	if (const auto w = Core::App().activePrimaryWindow()) {
		if (const auto sc = w->sessionController()) {
			return &sc->session();
		}
	}
	if (Core::App().domain().started()) {
		return Core::App().domain().active().maybeSession();
	}
	return nullptr;
}

PeerData *ResolvePeer(Main::Session *session, const QString &peerStr) {
	if (!session) return nullptr;
	auto clean = peerStr.trimmed();
	if (clean.isEmpty()) return nullptr;
	if (clean.startsWith('@')) {
		return session->data().peerByUsername(clean.mid(1));
	}
	bool ok = false;
	const auto raw = clean.toLongLong(&ok);
	if (ok && raw != 0) {
		if (raw < 0) {
			const auto absStr = QString::number(-raw);
			if (absStr.startsWith(u"100"_q)) {
				return session->data().peerLoaded(peerFromChannel(ChannelId(absStr.mid(3).toULongLong())));
			}
			return session->data().peerLoaded(peerFromChat(ChatId(uint64(-raw))));
		}
		if (const auto p = session->data().peerLoaded(PeerId(uint64(raw)))) {
			return p;
		}
		if (const auto u = session->data().userLoaded(UserId(uint64(raw)))) {
			return u;
		}
		if (const auto ch = session->data().channelLoaded(ChannelId(uint64(raw)))) {
			return ch;
		}
		if (const auto c = session->data().chatLoaded(ChatId(uint64(raw)))) {
			return c;
		}
	}
	return session->data().peerByUsername(clean);
}

} // namespace

struct Manager::Impl {
	bool initialized = false;
	QString pluginsDir;
	QString sdkDir;
#ifdef DESKTOP_APP_ENABLE_PLUGINS
	std::unique_ptr<py::scoped_interpreter> interpreter;
	std::unique_ptr<py::gil_scoped_release> mainGilRelease;
	py::object engine;
	bool pythonReady = false;
#endif // DESKTOP_APP_ENABLE_PLUGINS
};

Manager &Manager::instance() {
	static Manager result;
	return result;
}

Manager::Manager()
: _impl(std::make_unique<Impl>()) {
}

Manager::~Manager() {
	shutdown();
}

void Manager::initialize() {
	if (_impl->initialized) {
		return;
	}
	_impl->initialized = true;
	_impl->pluginsDir = QDir::cleanPath(cWorkingDir() + u"tdata/plugins"_q);
	_impl->sdkDir = QDir::cleanPath(
		QCoreApplication::applicationDirPath() + u"/plugins_sdk"_q);
	QDir().mkpath(_impl->pluginsDir);

#ifdef DESKTOP_APP_ENABLE_PLUGINS
	if (QDir(_impl->sdkDir).exists()) {
		gPythonShuttingDown.store(false, std::memory_order_release);
		try {
			_impl->interpreter = std::make_unique<py::scoped_interpreter>();
			// Keep all local py::module_ / py::object temporaries in an inner
			// scope so their Py_DECREF runs BEFORE mainGilRelease drops the GIL.
			{
				auto sys = py::module_::import("sys");
				sys.attr("path").attr("insert")(0, _impl->sdkDir.toStdString());

				auto clientUtils = py::module_::import("client_utils");
				clientUtils.attr("bind_host")(
					py::arg("run_on_ui") = py::cpp_function([](py::object fn, int delayMs) {
						auto sharedFn = std::shared_ptr<PyObject>(
							fn.release().ptr(),
							[](PyObject *obj) {
								if (!obj || gPythonShuttingDown.load(std::memory_order_acquire)) {
									return;
								}
								if (!Py_IsInitialized()) {
									return;
								}
								try {
									py::gil_scoped_acquire acquire;
									Py_DECREF(obj);
								} catch (...) {
								}
							});
						crl::on_main([sharedFn, delayMs] {
							if (gPythonShuttingDown.load(std::memory_order_acquire)) {
								return;
							}
							const auto exec = [sharedFn] {
								if (gPythonShuttingDown.load(std::memory_order_acquire)
									|| !Py_IsInitialized()) {
									return;
								}
								try {
									py::gil_scoped_acquire acquire;
									py::handle(sharedFn.get())();
								} catch (...) {
								}
							};
							if (delayMs > 0) {
								QTimer::singleShot(delayMs, exec);
							} else {
								exec();
							}
						});
					}, py::arg("fn"), py::arg("delay_ms") = 0),
				py::arg("show_toast_fn") = py::cpp_function([](const std::string &msg) {
					ShowHostToast(QString::fromStdString(msg));
				}),
				py::arg("send_message_fn") = py::cpp_function([](const std::string &peerStr, const std::string &text, int64_t replyToMsgId) {
					const auto p = QString::fromStdString(peerStr);
					const auto t = QString::fromStdString(text);
					crl::on_main([p, t, replyToMsgId] {
						auto *session = ActiveSession();
						if (!session) return;
						auto *peer = ResolvePeer(session, p);
						if (!peer) {
							if (const auto w = Core::App().activePrimaryWindow()) {
								if (const auto sc = w->sessionController()) {
									if (const auto h = sc->activeChatCurrent().history()) {
										peer = h->peer.get();
									}
								}
							}
						}
						if (!peer) return;
						const auto history = session->data().history(peer);
						auto action = Api::SendAction(history);
						if (replyToMsgId > 0) {
							action.replyTo = FullReplyTo{
								.messageId = FullMsgId(peer->id, MsgId(replyToMsgId)),
							};
						}
						Api::MessageToSend message(action);
						message.textWithTags = { t, {} };
						g_inPluginSend = true;
						session->api().sendMessage(std::move(message));
						g_inPluginSend = false;
					});
				}, py::arg("peer_id"), py::arg("text"), py::arg("reply_to_msg_id") = 0),
				py::arg("edit_message_fn") = py::cpp_function([](const std::string &peerStr, int64_t msgId, const std::string &text) {
					const auto p = QString::fromStdString(peerStr);
					const auto t = QString::fromStdString(text);
					crl::on_main([p, msgId, t] {
						auto *session = ActiveSession();
						auto *peer = ResolvePeer(session, p);
						if (!session || !peer || msgId <= 0) return;
						session->api().request(MTPmessages_EditMessage(
							MTP_flags(MTPmessages_EditMessage::Flag::f_message),
							peer->input(),
							MTP_int(int32(msgId)),
							MTP_string(t),
							MTPInputMedia(),
							MTPReplyMarkup(),
							MTPVector<MTPMessageEntity>(),
							MTP_int(0),
							MTP_int(0),
							MTP_int(0),
							MTPInputRichMessage()
						)).send();
					});
				}),
				py::arg("delete_message_fn") = py::cpp_function([](const std::string &peerStr, int64_t msgId, bool revoke) {
					const auto p = QString::fromStdString(peerStr);
					crl::on_main([p, msgId, revoke] {
						auto *session = ActiveSession();
						auto *peer = ResolvePeer(session, p);
						if (!session || !peer || msgId <= 0) return;
						if (const auto channel = peer->asChannel()) {
							session->api().request(MTPchannels_DeleteMessages(
								channel->inputChannel(),
								MTP_vector<MTPint>(1, MTP_int(int32(msgId)))
							)).send();
						} else {
							const auto flags = revoke
								? MTPmessages_DeleteMessages::Flag::f_revoke
								: MTPmessages_DeleteMessages::Flags(0);
							session->api().request(MTPmessages_DeleteMessages(
								MTP_flags(flags),
								MTP_vector<MTPint>(1, MTP_int(int32(msgId)))
							)).send();
						}
					});
				}),
				py::arg("open_chat_fn") = py::cpp_function([](const std::string &peerStr) {
					const auto p = QString::fromStdString(peerStr);
					crl::on_main([p] {
						if (const auto w = Core::App().activePrimaryWindow()) {
							if (const auto sc = w->sessionController()) {
								if (auto *peer = ResolvePeer(&sc->session(), p)) {
									sc->showPeerHistory(peer);
								} else if (!p.isEmpty()) {
									auto clean = p;
									if (clean.startsWith('@')) clean.remove(0, 1);
									sc->showPeerByLink(Window::PeerByLinkInfo{ .usernameOrId = clean });
								}
							}
						}
					});
				}),
				py::arg("get_current_chat_fn") = py::cpp_function([]() -> std::string {
					QJsonObject obj;
					if (const auto w = Core::App().activePrimaryWindow()) {
						if (const auto sc = w->sessionController()) {
							if (const auto h = sc->activeChatCurrent().history()) {
								auto *peer = h->peer.get();
								obj.insert(u"peer_id"_q, QString::number(peer->id.value));
								obj.insert(u"title"_q, peer->name());
								obj.insert(u"username"_q, peer->username());
								obj.insert(u"is_channel"_q, peer->isBroadcast());
								obj.insert(u"is_group"_q, peer->isMegagroup() || peer->isChat());
								obj.insert(u"is_user"_q, peer->isUser());
							}
						}
					}
					return QJsonDocument(obj).toJson(QJsonDocument::Compact).toStdString();
				}),
				py::arg("get_user_info_fn") = py::cpp_function([]() -> std::string {
					QJsonObject obj;
					if (auto *session = ActiveSession()) {
						const auto u = session->user();
						obj.insert(u"user_id"_q, QString::number(u->id.value));
						obj.insert(u"first_name"_q, u->firstName);
						obj.insert(u"last_name"_q, u->lastName);
						obj.insert(u"username"_q, u->username());
						obj.insert(u"is_premium"_q, session->premium());
					}
					return QJsonDocument(obj).toJson(QJsonDocument::Compact).toStdString();
				}),
				py::arg("copy_to_clipboard_fn") = py::cpp_function([](const std::string &text) {
					const auto t = QString::fromStdString(text);
					crl::on_main([t] {
						if (auto *cb = QGuiApplication::clipboard()) {
							cb->setText(t);
						}
					});
				}),
				py::arg("get_clipboard_fn") = py::cpp_function([]() -> std::string {
					if (auto *cb = QGuiApplication::clipboard()) {
						return cb->text().toStdString();
					}
					return {};
				}),
				py::arg("open_plugins_settings_fn") = py::cpp_function([] {
					crl::on_main([] {
						if (const auto w = Core::App().activePrimaryWindow()) {
							if (const auto sc = w->sessionController()) {
								sc->showSettings(Settings::PluginsId());
							}
						}
					});
				}),
				py::arg("notify_star_balance_fn") = py::cpp_function([this] {
					crl::on_main([this] {
						_starBalanceChanges.fire({});
					});
				}));

				auto engineMod = py::module_::import("plugin_engine");
				_impl->engine = engineMod.attr("PluginEngine")(_impl->pluginsDir.toStdString());
				_impl->engine.attr("load_all")();
			}
			_impl->pythonReady = true;
			_impl->mainGilRelease = std::make_unique<py::gil_scoped_release>();
		} catch (...) {
			_impl->pythonReady = false;
		}
	}
#endif // DESKTOP_APP_ENABLE_PLUGINS
	_starBalanceChanges.fire({});
	_changes.fire({});
}

void Manager::shutdown() {
	if (!_impl || !_impl->initialized) {
		return;
	}
#ifdef DESKTOP_APP_ENABLE_PLUGINS
	// Avoid calling Py_FinalizeEx() while background Python threads may still
	// be running during Core::Restart()/Core::Quit() (crashes python312.dll).
	gPythonShuttingDown.store(true, std::memory_order_release);
	_impl->pythonReady = false;
	_impl->engine.release();
	_impl->mainGilRelease.release();
	_impl->interpreter.release();
#endif // DESKTOP_APP_ENABLE_PLUGINS
	_impl->initialized = false;
}

bool Manager::isPythonRuntimeAvailable() const {
#ifdef DESKTOP_APP_ENABLE_PLUGINS
	return _impl->pythonReady;
#else
	return false;
#endif
}

QString Manager::pluginsDir() const {
	return _impl->pluginsDir.isEmpty()
		? QDir::cleanPath(cWorkingDir() + u"tdata/plugins"_q)
		: _impl->pluginsDir;
}

QString Manager::sdkDir() const {
	return _impl->sdkDir;
}

PluginInfo Manager::parseMetadata(const QString &filePath) const {
#ifdef DESKTOP_APP_ENABLE_PLUGINS
	if (_impl->pythonReady) {
		try {
			py::gil_scoped_acquire acquire;
			auto parser = py::module_::import("metadata_parser");
			auto meta = parser.attr("parse_metadata_from_file")(filePath.toStdString());
			PluginInfo info;
			info.id = QString::fromStdString(meta.attr("id").cast<std::string>());
			info.name = QString::fromStdString(meta.attr("name").cast<std::string>());
			info.description = QString::fromStdString(meta.attr("description").cast<std::string>());
			info.author = QString::fromStdString(meta.attr("author").cast<std::string>());
			info.version = QString::fromStdString(meta.attr("version").cast<std::string>());
			info.minVersion = QString::fromStdString(meta.attr("min_version").cast<std::string>());
			info.filePath = filePath;
			if (info.icon.isEmpty() && !info.filePath.isEmpty()) {
				info.icon = ParseMetadataCpp(info.filePath).icon;
			}
			for (const auto &r : meta.attr("requirements").cast<std::vector<std::string>>()) {
				info.requirements.push_back(QString::fromStdString(r));
			}
			return info;
		} catch (const std::exception &e) {
			auto info = ParseMetadataCpp(filePath);
			info.error = QString::fromUtf8(e.what());
			return info;
		}
	}
#endif
	return ParseMetadataCpp(filePath);
}

std::vector<PluginInfo> Manager::plugins() const {
	std::vector<PluginInfo> out;
#ifdef DESKTOP_APP_ENABLE_PLUGINS
	if (_impl->pythonReady) {
		try {
			py::gil_scoped_acquire acquire;
			auto list = _impl->engine.attr("list_plugins")().cast<py::list>();
			for (auto item : list) {
				auto d = item.cast<py::dict>();
				PluginInfo info;
				info.id = QString::fromStdString(d["id"].cast<std::string>());
				info.name = QString::fromStdString(d["name"].cast<std::string>());
				info.description = QString::fromStdString(d["description"].cast<std::string>());
				info.author = QString::fromStdString(d["author"].cast<std::string>());
				info.version = QString::fromStdString(d["version"].cast<std::string>());
				info.minVersion = QString::fromStdString(d["min_version"].cast<std::string>());
				info.filePath = QString::fromStdString(d["file_path"].cast<std::string>());
				if (info.icon.isEmpty() && !info.filePath.isEmpty()) {
					info.icon = ParseMetadataCpp(info.filePath).icon;
				}
				info.enabled = d["enabled"].cast<bool>();
				info.loaded = d["loaded"].cast<bool>();
				info.error = QString::fromStdString(d["error"].cast<std::string>());
				for (const auto &r : d["requirements"].cast<std::vector<std::string>>()) {
					info.requirements.push_back(QString::fromStdString(r));
				}
				out.push_back(std::move(info));
			}
			return out;
		} catch (...) {
		}
	}
#endif
	const auto dirPath = pluginsDir();
	const auto state = LoadStateJson(dirPath);
	const auto enabledObj = state.value(u"enabled"_q).toObject();
	QDir dir(dirPath);
	const auto entries = dir.entryInfoList(
		{ u"*.plugin"_q, u"*.py"_q },
		QDir::Files,
		QDir::Name);
	for (const auto &fi : entries) {
		if (fi.fileName().startsWith('_') || fi.fileName().startsWith('.')) {
			continue;
		}
		auto info = ParseMetadataCpp(fi.absoluteFilePath());
		info.enabled = enabledObj.value(info.id).toBool(false);
		info.loaded = false;
		out.push_back(std::move(info));
	}
	return out;
}

bool Manager::installPluginFile(
		const QString &filePath,
		bool enable,
		QString *errorOut) {
	if (!QFileInfo::exists(filePath)) {
		if (errorOut) *errorOut = u"File does not exist."_q;
		return false;
	}
#ifdef DESKTOP_APP_ENABLE_PLUGINS
	if (_impl->pythonReady) {
		try {
			py::gil_scoped_acquire acquire;
			_impl->engine.attr("install_plugin_file")(
				filePath.toStdString(),
				enable);
			_changes.fire({});
			return true;
		} catch (const std::exception &e) {
			if (errorOut) *errorOut = QString::fromUtf8(e.what());
			return false;
		}
	}
#endif
	const auto info = ParseMetadataCpp(filePath);
	const auto dirPath = pluginsDir();
	QDir().mkpath(dirPath);
	const auto destPath = dirPath + '/' + SanitizeId(info.id) + u".plugin"_q;
	if (QFileInfo(filePath).canonicalFilePath() != QFileInfo(destPath).canonicalFilePath()) {
		QFile::remove(destPath);
		if (!QFile::copy(filePath, destPath)) {
			if (errorOut) *errorOut = u"Failed to copy plugin file."_q;
			return false;
		}
	}
	auto state = LoadStateJson(dirPath);
	auto enabledObj = state.value(u"enabled"_q).toObject();
	enabledObj.insert(info.id, enable);
	state.insert(u"enabled"_q, enabledObj);
	SaveStateJson(dirPath, state);
	_changes.fire({});
	return true;
}

int Manager::installExamplePlugins(QString *errorOut) {
	const auto examplesPath = sdkDir() + u"/examples"_q;
	QDir dir(examplesPath);
	if (!dir.exists()) {
		if (errorOut) *errorOut = u"Examples folder not found: "_q + examplesPath;
		return 0;
	}
	int installed = 0;
	const auto entries = dir.entryInfoList({ u"*.plugin"_q, u"*.py"_q }, QDir::Files);
	for (const auto &fi : entries) {
		if (installPluginFile(fi.absoluteFilePath(), true, errorOut)) {
			++installed;
		}
	}
	return installed;
}

bool Manager::setPluginEnabled(const QString &pluginId, bool enabled) {
#ifdef DESKTOP_APP_ENABLE_PLUGINS
	if (_impl->pythonReady) {
		try {
			py::gil_scoped_acquire acquire;
			const auto ok = _impl->engine.attr("set_enabled")(
				pluginId.toStdString(),
				enabled).cast<bool>();
			_changes.fire({});
			return ok;
		} catch (...) {
			return false;
		}
	}
#endif
	const auto dirPath = pluginsDir();
	auto state = LoadStateJson(dirPath);
	auto enabledObj = state.value(u"enabled"_q).toObject();
	enabledObj.insert(pluginId, enabled);
	state.insert(u"enabled"_q, enabledObj);
	SaveStateJson(dirPath, state);
	_changes.fire({});
	return true;
}

void Manager::reloadAll() {
#ifdef DESKTOP_APP_ENABLE_PLUGINS
	if (_impl->pythonReady) {
		try {
			py::gil_scoped_acquire acquire;
			_impl->engine.attr("reload_all")();
		} catch (...) {
		}
	}
#endif
	_changes.fire({});
}

bool Manager::deletePlugin(const QString &pluginId) {
#ifdef DESKTOP_APP_ENABLE_PLUGINS
	if (_impl->pythonReady) {
		try {
			py::gil_scoped_acquire acquire;
			const auto ok = _impl->engine.attr("delete_plugin")(
				pluginId.toStdString()).cast<bool>();
			_changes.fire({});
			return ok;
		} catch (...) {
			return false;
		}
	}
#endif
	const auto list = plugins();
	bool removed = false;
	for (const auto &p : list) {
		if (p.id == pluginId && !p.filePath.isEmpty()) {
			removed = QFile::remove(p.filePath);
		}
	}
	const auto dirPath = pluginsDir();
	auto state = LoadStateJson(dirPath);
	auto enabledObj = state.value(u"enabled"_q).toObject();
	enabledObj.remove(pluginId);
	state.insert(u"enabled"_q, enabledObj);
	SaveStateJson(dirPath, state);
	_changes.fire({});
	return removed;
}

bool Manager::safeMode() const {
#ifdef DESKTOP_APP_ENABLE_PLUGINS
	if (_impl->pythonReady) {
		try {
			py::gil_scoped_acquire acquire;
			return _impl->engine.attr("is_safe_mode")().cast<bool>();
		} catch (...) {
		}
	}
#endif
	return LoadStateJson(pluginsDir()).value(u"safe_mode"_q).toBool(false);
}

void Manager::setSafeMode(bool enabled) {
#ifdef DESKTOP_APP_ENABLE_PLUGINS
	if (_impl->pythonReady) {
		try {
			py::gil_scoped_acquire acquire;
			_impl->engine.attr("set_safe_mode")(enabled);
			_changes.fire({});
			return;
		} catch (...) {
		}
	}
#endif
	const auto dirPath = pluginsDir();
	auto state = LoadStateJson(dirPath);
	state.insert(u"safe_mode"_q, enabled);
	SaveStateJson(dirPath, state);
	_changes.fire({});
}

std::vector<SettingItem> Manager::pluginSettings(
		const QString &pluginId) const {
	std::vector<SettingItem> out;
#ifdef DESKTOP_APP_ENABLE_PLUGINS
	if (_impl->pythonReady) {
		try {
			py::gil_scoped_acquire acquire;
			auto list = _impl->engine.attr("get_plugin_settings_schema")(
				pluginId.toStdString()).cast<py::list>();
			for (auto item : list) {
				auto d = item.cast<py::dict>();
				SettingItem s;
				s.index = d["index"].cast<int>();
				s.type = QString::fromStdString(d["type"].cast<std::string>());
				s.key = QString::fromStdString(d["key"].cast<std::string>());
				s.text = QString::fromStdString(d["text"].cast<std::string>());
				s.subtext = QString::fromStdString(d["subtext"].cast<std::string>());
				s.hint = QString::fromStdString(d["hint"].cast<std::string>());
				s.accent = d["accent"].cast<bool>();
				s.red = d["red"].cast<bool>();
				s.multiline = d["multiline"].cast<bool>();
				s.maxLength = d["max_length"].cast<int>();
				s.boolValue = d["bool_value"].cast<bool>();
				s.intValue = d["int_value"].cast<int>();
				s.stringValue = QString::fromStdString(d["string_value"].cast<std::string>());
				for (const auto &it : d["items"].cast<std::vector<std::string>>()) {
					s.items.push_back(QString::fromStdString(it));
				}
				out.push_back(std::move(s));
			}
		} catch (...) {
		}
	}
#endif
	return out;
}

bool Manager::setPluginSetting(
		const QString &pluginId,
		const QString &key,
		const QVariant &value) {
#ifdef DESKTOP_APP_ENABLE_PLUGINS
	if (_impl->pythonReady) {
		try {
			py::gil_scoped_acquire acquire;
			py::object pyVal = py::none();
			if (value.typeId() == QMetaType::Bool) {
				pyVal = py::bool_(value.toBool());
			} else if (value.typeId() == QMetaType::Int) {
				pyVal = py::int_(value.toInt());
			} else {
				pyVal = py::str(value.toString().toStdString());
			}
			if (_impl->engine.attr("update_plugin_setting")(
					pluginId.toStdString(),
					key.toStdString(),
					pyVal).cast<bool>()) {
				_changes.fire({});
				return true;
			}
		} catch (...) {
		}
	}
#endif
	// JSON fallback so native overlays (e.g. Clawd) always persist and update live.
	const auto settingsDir = pluginsDir() + u"/.settings"_q;
	QDir().mkpath(settingsDir);
	const auto filePath = settingsDir + u"/"_q + pluginId + u".json"_q;
	QJsonObject obj;
	{
		QFile f(filePath);
		if (f.open(QIODevice::ReadOnly)) {
			obj = QJsonDocument::fromJson(f.readAll()).object();
		}
	}
	if (value.typeId() == QMetaType::Bool) {
		obj.insert(key, value.toBool());
	} else if (value.typeId() == QMetaType::Int) {
		obj.insert(key, value.toInt());
	} else {
		obj.insert(key, value.toString());
	}
	QFile out(filePath);
	if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		out.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
		out.close();
		_changes.fire({});
		return true;
	}
	return false;
}

bool Manager::triggerSettingClick(const QString &pluginId, int index) {
#ifdef DESKTOP_APP_ENABLE_PLUGINS
	if (_impl->pythonReady) {
		try {
			py::gil_scoped_acquire acquire;
			return _impl->engine.attr("trigger_setting_click")(
				pluginId.toStdString(),
				index).cast<bool>();
		} catch (...) {
		}
	}
#endif
	return false;
}

QStringList Manager::pluginLogs(const QString &pluginId) const {
	QStringList out;
#ifdef DESKTOP_APP_ENABLE_PLUGINS
	if (_impl->pythonReady) {
		try {
			py::gil_scoped_acquire acquire;
			for (const auto &line : _impl->engine.attr("get_plugin_logs")(
					pluginId.toStdString()).cast<std::vector<std::string>>()) {
				out.push_back(QString::fromStdString(line));
			}
		} catch (...) {
		}
	}
#endif
	return out;
}

void Manager::clearPluginLogs(const QString &pluginId) {
#ifdef DESKTOP_APP_ENABLE_PLUGINS
	if (_impl->pythonReady) {
		try {
			py::gil_scoped_acquire acquire;
			_impl->engine.attr("clear_plugin_logs")(pluginId.toStdString());
		} catch (...) {
		}
	}
#endif
}

std::vector<MenuItem> Manager::menuItems(const QString &menuType) const {
	std::vector<MenuItem> out;
#ifdef DESKTOP_APP_ENABLE_PLUGINS
	if (_impl->pythonReady) {
		try {
			py::gil_scoped_acquire acquire;
			auto list = _impl->engine.attr("get_menu_items")(
				menuType.toStdString()).cast<py::list>();
			for (auto item : list) {
				auto d = item.cast<py::dict>();
				MenuItem m;
				m.pluginId = QString::fromStdString(d["plugin_id"].cast<std::string>());
				m.itemId = QString::fromStdString(d["item_id"].cast<std::string>());
				m.menuType = QString::fromStdString(d["menu_type"].cast<std::string>());
				m.text = QString::fromStdString(d["text"].cast<std::string>());
				m.subtext = QString::fromStdString(d["subtext"].cast<std::string>());
				m.icon = QString::fromStdString(d["icon"].cast<std::string>());
				m.priority = d["priority"].cast<int>();
				out.push_back(std::move(m));
			}
		} catch (...) {
		}
	}
#endif
	return out;
}

bool Manager::triggerMenuItem(
		const QString &pluginId,
		const QString &itemId,
		const QString &contextJson) {
#ifdef DESKTOP_APP_ENABLE_PLUGINS
	if (_impl->pythonReady) {
		try {
			py::gil_scoped_acquire acquire;
			auto jsonMod = py::module_::import("json");
			auto ctx = jsonMod.attr("loads")(contextJson.toStdString());
			const auto ok = _impl->engine.attr("trigger_menu_item")(
				pluginId.toStdString(),
				itemId.toStdString(),
				ctx).cast<bool>();
			if (ok) {
				crl::on_main([this] {
					_starBalanceChanges.fire({});
					_changes.fire({});
				});
			}
			return ok;
		} catch (...) {
		}
	}
#endif
	return false;
}

SendHookResult Manager::dispatchSendMessage(
		int account,
		quint64 peerId,
		const QString &text) {
	SendHookResult result;
	result.text = text;
	if (g_inPluginSend) {
		return result;
	}
	_userSentMessage.fire_copy(text);
#ifdef DESKTOP_APP_ENABLE_PLUGINS
	if (_impl->pythonReady) {
		try {
			py::gil_scoped_acquire acquire;
			auto d = _impl->engine.attr("dispatch_send_message")(
				account,
				peerId,
				text.toStdString()).cast<py::dict>();
			const auto strat = QString::fromStdString(d["strategy"].cast<std::string>());
			result.text = QString::fromStdString(d["text"].cast<std::string>());
			if (strat == u"CANCEL"_q) {
				result.strategy = SendHookResult::Strategy::Cancel;
			} else if (strat == u"MODIFY"_q) {
				result.strategy = SendHookResult::Strategy::Modify;
			} else if (strat == u"MODIFY_FINAL"_q) {
				result.strategy = SendHookResult::Strategy::ModifyFinal;
			}
		} catch (...) {
		}
	}
#endif
	return result;
}

void Manager::dispatchMessageDeleted(
		quint64 peerId,
		qint64 msgId,
		const QString &text) {
#ifdef DESKTOP_APP_ENABLE_PLUGINS
	if (_impl->pythonReady) {
		try {
			py::gil_scoped_acquire acquire;
			_impl->engine.attr("dispatch_message_deleted")(
				peerId,
				msgId,
				text.toStdString());
		} catch (...) {
		}
	}
#endif
}

void Manager::dispatchMessageEdited(
		quint64 peerId,
		qint64 msgId,
		const QString &oldText,
		const QString &newText) {
#ifdef DESKTOP_APP_ENABLE_PLUGINS
	if (_impl->pythonReady) {
		try {
			py::gil_scoped_acquire acquire;
			_impl->engine.attr("dispatch_message_edited")(
				peerId,
				msgId,
				oldText.toStdString(),
				newText.toStdString());
		} catch (...) {
		}
	}
#endif
}

rpl::producer<> Manager::changes() const {
	return _changes.events();
}

rpl::producer<> Manager::starBalanceChanges() const {
	return _starBalanceChanges.events();
}

rpl::producer<QString> Manager::userSentMessage() const {
	return _userSentMessage.events();
}

std::optional<std::pair<qint64, qint32>> Manager::fakeCreditsBalance(
		bool ton) const {
#ifdef DESKTOP_APP_ENABLE_PLUGINS
	if (_impl && _impl->pythonReady) {
		try {
			py::gil_scoped_acquire acquire;
			auto res = _impl->engine.attr("query_fake_balance")(ton);
			if (!res.is_none()) {
				auto tup = res.cast<py::tuple>();
				if (tup.size() >= 2) {
					return std::make_pair(
						tup[0].cast<qint64>(),
						tup[1].cast<qint32>());
				}
			}
		} catch (...) {
		}
	}
#endif
	return std::nullopt;
}

} // namespace Plugins
