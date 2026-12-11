string(TIMESTAMP BUILD_TIMESTAMP "%d/%m/%Y - %H:%M")

set(JSON_CONTENT [==[
{
    "project_version": "@PROJECT_VER@",
    "build_timestamp": "@BUILD_TIMESTAMP@"
}
]==])

string(CONFIGURE "${JSON_CONTENT}" FORMATTED_JSON @ONLY)

file(WRITE "${OUTPUT_FILE}" "${FORMATTED_JSON}")