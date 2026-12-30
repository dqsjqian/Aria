#include <aria/adapters/jni/JniAdapter.hpp>
#include <aria/binding/binding_engine.hpp>

#include <memory>
#include <string>

// Needs a Java VM, so this file is only compiled and linked.
bool platform(int&, char** argv) {
    auto* env = reinterpret_cast<JNIEnv*>(argv);
    aria::Property<std::string> name{"first"};
    aria::adapters::jni::JniView view(env, nullptr);
    aria::binding::BindingEngine engine(std::make_shared<aria::adapters::jni::JniAdapter>(env));
    engine.bind_text(name, view);
    return true;
}
