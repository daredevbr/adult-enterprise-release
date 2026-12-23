cmake_minimum_required(VERSION 3.24)
get_filename_component(dir "${ASI}" DIRECTORY)
get_filename_component(module "${ASI}" NAME)
if(NOT module STREQUAL "AdultEnterprise.asi" OR NOT VERSION STREQUAL "0.5.0")
    message(FATAL_ERROR "Update the ABI and distribution contract together")
endif()
file(SHA256 "${ASI}" digest)
file(SHA256 "${HEADER}" sdk_digest)
file(SHA256 "${ONLYGRAM}" phone_digest)
file(READ "${ONLYGRAM}" phone)
file(READ "${HEADER}" sdk)
if(NOT sdk MATCHES "AE_RUNTIME_VERSION 0x000500u" OR NOT sdk MATCHES "AE_RUNTIME_MAJOR 2u" OR
   NOT phone MATCHES "AE_OG_MAJOR 1u" OR NOT phone MATCHES "AE_OG_ENTRY \"AdultEnterpriseGetOnlygram\"")
    message(FATAL_ERROR "SDK and provider versions diverged")
endif()
set(manifest "${dir}/AdultEnterprise.manifest.json")
file(WRITE "${manifest}.tmp" "{
  \"schema\": 1,
  \"provider\": \"Adult Enterprise\",
  \"version\": \"${VERSION}\",
  \"abi\": 2,
  \"module\": \"${module}\",
  \"entry\": \"AdultEnterpriseGetApi\",
  \"arch\": \"x64\",
  \"sha256\": \"${digest}\",
  \"sdkSha256\": \"${sdk_digest}\",
  \"onlygramAbi\": 1,
  \"onlygramEntry\": \"AdultEnterpriseGetOnlygram\",
  \"onlygramSdkSha256\": \"${phone_digest}\",
  \"content\": \"AdultEnterprise\",
  \"config\": \"AdultEnterprise.ini\",
  \"conflicts\": [\"OStimGTA.asi\"],
  \"requires\": [\"ViceHook.dll\", \"vise_core.dll\"]
}
")
file(RENAME "${manifest}.tmp" "${manifest}")
