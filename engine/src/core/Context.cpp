#include "Context.hpp"

ApplicationContext& ApplicationContext::getInstance() {
    static ApplicationContext instance;
    return instance;
}
