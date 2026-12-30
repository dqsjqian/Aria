#include <aria/adapters/http/http_adapter.hpp>
#include <aria/adapters/qt6/qt_adapter.hpp>
#include <aria/adapters/qt6/qt_view.hpp>
#include <aria/binding/binding_engine.hpp>

#include <QApplication>
#include <QLineEdit>

#include <memory>
#include <string>

#ifdef __APPLE__
bool appkit();
#endif

namespace {

bool qt(int& argc, char** argv) {
    QApplication application(argc, argv);
    QLineEdit edit;
    aria::Property<std::string> name{"first"};
    aria::adapters::qt6::QtView view(&edit);
    aria::binding::BindingEngine engine(std::make_shared<aria::adapters::qt6::QtAdapter>());
    engine.bind_text(name, view);
    const bool shown = edit.text() == "first";
    edit.setText("second");
    return shown && name.get() == "second";
}

bool http() {
    aria::adapters::http::HttpAdapterConfig config;
    config.port = 0;
    aria::adapters::http::HttpAdapter plain(config);
    if (!plain.start() || plain.actual_port() == 0) return false;
    plain.stop();
    // Reaches OpenSSL through Mira: a missing certificate must be refused.
    config.tls_cert_file = config.tls_key_file = "missing.pem";
    return !aria::adapters::http::HttpAdapter(config).start();
}

}  // namespace

bool platform(int& argc, char** argv) {
#ifdef __APPLE__
    if (!appkit()) return false;
#endif
    return qt(argc, argv) && http();
}
