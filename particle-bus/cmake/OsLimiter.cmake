# os.limiter's headers (header-only), pinned to one commit.
# This commit is on os.limiter's main.
# To build against a local checkout: -DFETCHCONTENT_SOURCE_DIR_OSLIMITER=/path/to/os.limiter
include(FetchContent)
FetchContent_Declare(oslimiter
  GIT_REPOSITORY https://github.com/austinatchley/os.limiter.git
  GIT_TAG dae501674263236dcab9d75471dac14729a02fb9
  SOURCE_SUBDIR headers-only)   # a folder that does not exist: fetch the files, do not build the project
FetchContent_MakeAvailable(oslimiter)
add_library(os_limiter INTERFACE)
target_include_directories(os_limiter SYSTEM INTERFACE ${oslimiter_SOURCE_DIR}/cpp/include ${oslimiter_SOURCE_DIR}/cpp/third_party)
