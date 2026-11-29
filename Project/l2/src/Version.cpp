#include <ERHI/Version.h>

namespace ERHI {

PackageVersion GetPackageVersion() {
    return {ERHI_VERSION_MAJOR, ERHI_VERSION_MINOR, ERHI_VERSION_PATCH};
}

}
