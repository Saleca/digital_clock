#include "clock_face.h"
#include "led_strip.h"
#include "cJSON.h"
#include "server_manager.h"
#include "time_manager.h"
#include "wifi_manager.h"
#include "debug_manager.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "main.h"

typedef enum
{
    cardinal_12 = 24,
    ordinal_1 = 24 + 5,
    ordinal_2 = 24 + 10,
    cardinal_3 = 24 + 15,
    ordinal_4 = 24 + 20,
    ordinal_5 = 24 + 25,
    cardinal_6 = 24 + 30,
    ordinal_7 = 24 + 35,
    ordinal_8 = 24 + 40,
    cardinal_9 = 24 + 45,
    ordinal_10 = 24 + 50,
    ordinal_11 = 24 + 55,
} clock_face_tick;

static int get_hour_index(int hour);
static int get_minute_index(int minute);
static void set_hour(int hour);
static void set_minute(int minute);
static void set_second(int second);
static void set_default_clock_face(void);
static uint8_t effective_brightness(uint8_t relative_brightness, uint8_t global_brightness);
static void set_colours(void);
static void set_background_colours();
static void update_background();
static bool save_clock_pallet();
static bool load_clock_pallet();

static bool valid_hue(int val);
static bool valid_percent(int val);
static bool decode_json_colour(cJSON *obj, colour_hsv_t *out);
static cJSON *encode_json_colour(const colour_hsv_t *c);

static esp_err_t get_clock_handler(httpd_req_t *req);
static esp_err_t post_clock_handler(httpd_req_t *req);
static esp_err_t save_handler(httpd_req_t *req);

static const char *TAG = "CLOCK_FACE";
static const char *nvs_clock_face = "data";
#define HOUR_LED_COUNT 24
#define MIN_LED_COUNT 60
#define LED_COUNT (HOUR_LED_COUNT + MIN_LED_COUNT)

static route_t get_clock_route = {
    .uri = "/get/clock",
    .method = HTTP_GET,
    .route_handler = get_clock_handler,
    .args = NULL,
};

static route_t post_clock_route = {
    .uri = "/post/clock",
    .method = HTTP_POST,
    .route_handler = post_clock_handler,
    .args = NULL,
};

static route_t save_route = {
    .uri = "/post/clock_save",
    .method = HTTP_POST,
    .route_handler = save_handler,
    .args = NULL,
};

static led_strip_handle_t led_strip;
clock_face_t clock_face = {0};

static int current_hour = -1;
static int current_minute = -1;
int current_second = -1;

colour_rgb_t hours_colour;
colour_rgb_t minutes_colour;
colour_rgb_t seconds_colour;

colour_rgb_t cardinal_colour;
colour_rgb_t ordinal_colour;
colour_rgb_t fraction_colour;

uint8_t current_brightness;

// can be used for full hue animation on the spin or simply to map the replacement colour easily
colour_rgb_t background_colours[LED_COUNT];

void clock_face_init(gpio_num_t data_gpio)
{
    led_strip_config_t strip_config = {
        .strip_gpio_num = data_gpio,
        .max_leds = LED_COUNT,
        .led_model = LED_MODEL_WS2812,
        .color_component_format = LED_STRIP_COLOR_COMPONENT_FMT_GRB,
        .flags = {
            .invert_out = false,
        }};

    led_strip_rmt_config_t rmt_config = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = (10 * 1000 * 1000),
        .mem_block_symbols = 0,
        .flags = {
            .with_dma = 0,
        }};

    ESP_ERROR_CHECK(led_strip_new_rmt_device(&strip_config, &rmt_config, &led_strip));

    if (!load_clock_pallet())
    {
        set_default_clock_face();
    }

    current_brightness = clock_face.night_brightness;
    set_colours();
    clock_face_update_fill_colours();
}

void clock_face_register_route()
{
    server_manager_add_route(&get_clock_route);
    server_manager_add_route(&post_clock_route);
    server_manager_add_route(&save_route);
}

static bool valid_hue(int val)
{
    return val >= 0 && val <= 360;
}

static bool valid_percent(int val)
{
    return val >= 0 && val <= 100;
}

static bool decode_json_colour(cJSON *obj, colour_hsv_t *out)
{
    if (!cJSON_IsObject(obj))
        return false;

    cJSON *j_h = cJSON_GetObjectItem(obj, "h");
    cJSON *j_s = cJSON_GetObjectItem(obj, "s");
    cJSON *j_v = cJSON_GetObjectItem(obj, "v");

    if (!cJSON_IsNumber(j_h) || !valid_hue(j_h->valueint))
    {
        return false;
    }
    if (!cJSON_IsNumber(j_s) || !valid_percent(j_s->valueint))
    {
        return false;
    }
    if (!cJSON_IsNumber(j_v) || !valid_percent(j_v->valueint))
    {
        return false;
    }

    out->hue = (uint16_t)j_h->valueint;
    out->saturation = (uint8_t)j_s->valueint;
    out->brightness = (uint8_t)j_v->valueint;
    return true;
}

static cJSON *encode_json_colour(const colour_hsv_t *c)
{
    cJSON *obj = cJSON_CreateObject();
    cJSON_AddNumberToObject(obj, "h", c->hue);
    cJSON_AddNumberToObject(obj, "s", c->saturation);
    cJSON_AddNumberToObject(obj, "v", c->brightness);
    return obj;
}

static esp_err_t get_clock_handler(httpd_req_t *req)
{
    cJSON *root = cJSON_CreateObject();
    cJSON_AddItemToObject(root, "hours_hsv", encode_json_colour(&clock_face.hours_hsv));

    cJSON_AddItemToObject(root, "minutes_hsv", encode_json_colour(&clock_face.minutes_hsv));

    cJSON_AddItemToObject(root, "seconds_hsv", encode_json_colour(&clock_face.seconds_hsv));
    cJSON_AddBoolToObject(root, "seconds_render", clock_face.seconds_render);

    cJSON_AddItemToObject(root, "cardinal_hsv", encode_json_colour(&clock_face.cardinal_hsv));
    cJSON_AddBoolToObject(root, "cardinal_render", clock_face.cardinal_render);

    cJSON_AddItemToObject(root, "ordinal_hsv", encode_json_colour(&clock_face.ordinal_hsv));
    cJSON_AddBoolToObject(root, "ordinal_render", clock_face.ordinal_render);

    cJSON_AddItemToObject(root, "fraction_hsv", encode_json_colour(&clock_face.fraction_hsv));
    cJSON_AddBoolToObject(root, "fraction_render", clock_face.fraction_render);

    cJSON_AddNumberToObject(root, "day_brightness", clock_face.day_brightness);
    cJSON_AddNumberToObject(root, "night_brightness", clock_face.night_brightness);

    char *json = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);

    if (!json)
    {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, json);

    free(json);
    return ESP_OK;
}

static esp_err_t post_clock_handler(httpd_req_t *req)
{
    char buf[512];
    int received = httpd_req_recv(req, buf, sizeof(buf) - 1);

    if (received <= 0)
    {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }
    buf[received] = '\0';

    cJSON *root = cJSON_Parse(buf);
    if (!root)
    {
        httpd_resp_set_status(req, "400 Bad Request");
        httpd_resp_sendstr(req, "{\"error\":\"invalid json\"}");
        return ESP_OK;
    }

    clock_face_t preview_face = {0};

    if (!decode_json_colour(cJSON_GetObjectItem(root, "hours_hsv"), &preview_face.hours_hsv) ||
        !decode_json_colour(cJSON_GetObjectItem(root, "minutes_hsv"), &preview_face.minutes_hsv) ||
        !decode_json_colour(cJSON_GetObjectItem(root, "seconds_hsv"), &preview_face.seconds_hsv) ||
        !decode_json_colour(cJSON_GetObjectItem(root, "cardinal_hsv"), &preview_face.cardinal_hsv) ||
        !decode_json_colour(cJSON_GetObjectItem(root, "ordinal_hsv"), &preview_face.ordinal_hsv) ||
        !decode_json_colour(cJSON_GetObjectItem(root, "fraction_hsv"), &preview_face.fraction_hsv))
    {
        cJSON_Delete(root);
        httpd_resp_set_status(req, "400 Bad Request");
        httpd_resp_sendstr(req, "{\"error\":\"invalid colour, expected h 0-360, s/v 0-100\"}");
        return ESP_OK;
    }

    cJSON *json_seconds_render = cJSON_GetObjectItem(root, "seconds_render");
    cJSON *json_cardinal_render = cJSON_GetObjectItem(root, "cardinal_render");
    cJSON *json_ordinal_render = cJSON_GetObjectItem(root, "ordinal_render");
    cJSON *json_fraction_render = cJSON_GetObjectItem(root, "fraction_render");
    cJSON *json_day_brightness = cJSON_GetObjectItem(root, "day_brightness");
    cJSON *json_night_brightness = cJSON_GetObjectItem(root, "night_brightness");

    if (!cJSON_IsBool(json_seconds_render) ||
        !cJSON_IsBool(json_cardinal_render) ||
        !cJSON_IsBool(json_ordinal_render) ||
        !cJSON_IsBool(json_fraction_render))
    {
        cJSON_Delete(root);
        httpd_resp_set_status(req, "400 Bad Request");
        httpd_resp_sendstr(req, "{\"error\":\" x_render must be booleans\"}");
        return ESP_OK;
    }

    if (!cJSON_IsNumber(json_day_brightness) || !valid_percent(json_day_brightness->valueint) ||
        !cJSON_IsNumber(json_night_brightness) || !valid_percent(json_night_brightness->valueint) ||
        json_night_brightness->valueint > json_day_brightness->valueint)
    {
        cJSON_Delete(root);
        httpd_resp_set_status(req, "400 Bad Request");
        httpd_resp_sendstr(req, "{\"error\":\"day/night brightness must be 0-100 and night <= day\"}");
        return ESP_OK;
    }

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, "{\"ok\":true}");

    preview_face.seconds_render = cJSON_IsTrue(json_seconds_render);
    preview_face.cardinal_render = cJSON_IsTrue(json_cardinal_render);
    preview_face.ordinal_render = cJSON_IsTrue(json_ordinal_render);
    preview_face.fraction_render = cJSON_IsTrue(json_fraction_render);
    preview_face.day_brightness = (uint8_t)json_day_brightness->valueint;
    preview_face.night_brightness = (uint8_t)json_night_brightness->valueint;

    cJSON_Delete(root);

    clock_face = preview_face;
    clock_face_set_day_mode(wifi_manager_sta_connected ? time_manager_is_day() : false);
    time_manager_wake();
    
    return ESP_OK;
}

static esp_err_t save_handler(httpd_req_t *req)
{
    if (save_clock_pallet())
    {
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, "{\"ok\":true}");
        return ESP_OK;
    }
    else
    {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }
}

static bool save_clock_pallet()
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(TAG, NVS_READWRITE, &nvs);
    if (err != ESP_OK)
    {
        debug_manager_add_log("failled to open nvs with err: %s. %s - %d", esp_err_to_name(err), __FILE__, __LINE__);
        return false;
    }

    err = nvs_set_blob(nvs, nvs_clock_face, &clock_face, sizeof(clock_face_t));
    if (err != ESP_OK)
    {
        debug_manager_add_log("failled to save clock face");
    }
    else
    {
        err = nvs_commit(nvs);
    }

    nvs_close(nvs);
    return err == ESP_OK;
}

static bool load_clock_pallet()
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(TAG, NVS_READONLY, &nvs);
    if (err != ESP_OK)
    {
        debug_manager_add_log("failled to open nvs with err: %s. %s - %d", esp_err_to_name(err), __FILE__, __LINE__);
        return false;
    }

    size_t len = sizeof(clock_face_t);
    err = nvs_get_blob(nvs, nvs_clock_face, &clock_face, &len);
    if (err != ESP_OK || len != sizeof(clock_face_t))
    {
        debug_manager_add_log("failled to load clock face");
        err = ESP_ERR_NVS_INVALID_LENGTH;
    }

    nvs_close(nvs);
    return err == ESP_OK;
}

static void set_default_clock_face(void)
{
    colour_hsv_t colour_hs = {
        .hue = 0,
        .saturation = 100,
        .brightness = 100,
    };

    colour_hs.hue = HUE_CYAN;
    clock_face.hours_hsv = colour_hs;
    clock_face.minutes_hsv = colour_hs;

    clock_face.seconds_render = true;
    colour_hs.saturation = 0;
    colour_hs.brightness = 50;
    clock_face.seconds_hsv = colour_hs;

    clock_face.cardinal_render = true;
    colour_hs.hue = HUE_RED;
    colour_hs.saturation = 100;
    colour_hs.brightness = 50;
    clock_face.cardinal_hsv = colour_hs;

    clock_face.ordinal_render = true;
    colour_hs.hue = HUE_ORANGE;
    colour_hs.saturation = 100;
    colour_hs.brightness = 25;
    clock_face.ordinal_hsv = colour_hs;

    clock_face.fraction_render = false;
    colour_hs.saturation = 0;
    colour_hs.brightness = 0;
    clock_face.fraction_hsv = colour_hs;

    clock_face.day_brightness = 50;
    clock_face.night_brightness = 5;
}

static void set_background_colours()
{
    for (int i = 0; i < LED_COUNT; i++)
    {
        switch (i)
        {
        case cardinal_12:
        case cardinal_3:
        case cardinal_6:
        case cardinal_9:
            background_colours[i] = cardinal_colour;
            break;
        case ordinal_1:
        case ordinal_2:
        case ordinal_4:
        case ordinal_5:
        case ordinal_7:
        case ordinal_8:
        case ordinal_10:
        case ordinal_11:
            background_colours[i] = ordinal_colour;
            break;
        default:
            background_colours[i] = fraction_colour;
            break;
        }
    }
}

void clock_face_update_fill_colours(void)
{
    update_background();
}
// clock_face_fill_hours(background_colours);
// clock_face_fill_minutes(background_colours);

void clock_face_set_day_mode(bool day)
{
    if (day)
    {
        current_brightness = clock_face.day_brightness;
    }
    else
    {
        current_brightness = clock_face.night_brightness;
    }
    set_colours();
    clock_face_update_fill_colours();
    clock_face_set_time(current_hour, current_minute, current_second);
}

static uint8_t effective_brightness(uint8_t relative_brightness, uint8_t global_brightness)
{
    return (uint8_t)((relative_brightness * global_brightness + 50) / 100);
}

static colour_rgb_t convert_colour(colour_hsv_t hsv)
{
    return hsv2rgb((colour_hsv_t){
        .hue = hsv.hue,
        .saturation = hsv.saturation,
        .brightness = effective_brightness(hsv.brightness, current_brightness),
    });
}

static void set_colours(void)
{
    hours_colour = convert_colour(clock_face.hours_hsv);
    minutes_colour = convert_colour(clock_face.minutes_hsv);

    if (clock_face.seconds_render)
    {
        seconds_colour = convert_colour(clock_face.seconds_hsv);
    }
    else
    {
        seconds_colour = RGB_BLACK;
    }

    if (clock_face.cardinal_render)
    {
        cardinal_colour = convert_colour(clock_face.cardinal_hsv);
    }
    else
    {
        cardinal_colour = RGB_BLACK;
    }

    if (clock_face.ordinal_render)
    {
        ordinal_colour = convert_colour(clock_face.ordinal_hsv);
    }
    else
    {
        ordinal_colour = RGB_BLACK;
    }

    if (clock_face.fraction_render)
    {
        fraction_colour = convert_colour(clock_face.fraction_hsv);
    }
    else
    {
        fraction_colour = RGB_BLACK;
    }

    set_background_colours();
}

void clock_face_set_time(int hour, int minute, int second)
{
    // ESP_LOGI(TAG, "%d:%d:%d", hour, minute, clock_face.seconds_render ? second : -1);

    set_hour(hour);
    set_minute(minute);
    set_second(second);

    led_strip_refresh(led_strip);
}

static void set_second(int second)
{
    if (!clock_face.seconds_render)
    {
        if (current_second == -1)
        {
            return;
        }

        second = -1;
    }

    if (current_second != -1)
    {
        if (current_second == current_minute)
        {
            set_minute(current_minute);
        }
        else
        {
            clock_face_set_pixel(get_minute_index(current_second), background_colours[get_minute_index(current_second)]);
        }
    }

    current_second = second;
    if (current_second < 0 || current_second > 59)
    {
        return;
    }

    // ESP_LOGI(TAG, "second %d - index %d", current_second, get_minute_index(current_second));
    clock_face_set_pixel(get_minute_index(current_second), seconds_colour);
}

static void set_minute(int minute)
{
    if (current_minute != -1)
    {
        clock_face_set_pixel(get_minute_index(current_minute), background_colours[get_minute_index(current_minute)]);
    }

    current_minute = minute;
    if (current_minute < 0 || current_minute > 59)
    {
        return;
    }

    // ESP_LOGI(TAG, "minute %d - index %d", current_minute, get_minute_index(current_minute));
    clock_face_set_pixel(get_minute_index(current_minute), minutes_colour);
}

static void set_hour(int hour)
{
    int hour_index;
    if (current_hour != -1)
    {
        hour_index = get_hour_index(current_hour);
        clock_face_set_pixel(hour_index, background_colours[hour_index]);
        clock_face_set_pixel(hour_index + 1, background_colours[hour_index]);
    }

    current_hour = hour;
    if (current_hour < 0 || current_hour > 11)
    {
        return;
    }

    hour_index = get_hour_index(current_hour);

    // ESP_LOGI(TAG, "hour %d - index %d", current_hour, hour_index);
    clock_face_set_pixel(hour_index, hours_colour);
    clock_face_set_pixel(hour_index + 1, hours_colour);
}

void clock_face_set_pixel(int i, colour_rgb_t colour)
{
    // ESP_LOGI(TAG, "i %d - colour (%d,%d,%d)", i, colour.red, colour.green, colour.blue);
    led_strip_set_pixel(led_strip, i, colour.red, colour.green, colour.blue);
}

static void update_background()
{
    for (int i = 0; i < LED_COUNT; i++)
    {
        clock_face_set_pixel(i, background_colours[i]);
    }
}

void clock_face_fill_hours(colour_rgb_t colour)
{
    for (int i = 0; i < HOUR_LED_COUNT; i++)
    {
        clock_face_set_pixel(i, colour);
    }
}
void clock_face_fill_minutes(colour_rgb_t colour)
{
    for (int i = HOUR_LED_COUNT; i < LED_COUNT; i++)
    {
        clock_face_set_pixel(i, colour);
    }
}

// 0-11
static int get_hour_index(int hour)
{ //
    return hour * 2;
}

// 0-59
static int get_minute_index(int minute)
{ //
    return HOUR_LED_COUNT + minute;
}

// ANIMATIONS
void clock_face_spin_hours(int delay)
{
    for (int i = 0; i < 12; i++)
    {
        set_hour(i);
        led_strip_refresh(led_strip);
        vTaskDelay(pdMS_TO_TICKS(delay));
    }
}

void clock_face_flash_animation(uint8_t brightness)
{
    clock_face_colour_wheel(brightness);
    vTaskDelay(pdMS_TO_TICKS(500));
    led_strip_clear(led_strip);
    vTaskDelay(pdMS_TO_TICKS(100));
    clock_face_colour_wheel(brightness);
    vTaskDelay(pdMS_TO_TICKS(100));
    led_strip_clear(led_strip);
    vTaskDelay(pdMS_TO_TICKS(100));
}

void clock_face_colour_wheel(uint8_t brightness)
{
    colour_hsv_t colour = {
        .hue = 0,
        .brightness = brightness,
        .saturation = 100,
    };
    int hue_step = 360 / (LED_COUNT - HOUR_LED_COUNT);
    int hue_step_hour = 360 / 12;
    colour.hue = 0;
    for (int i = 0; i < HOUR_LED_COUNT; i += 2)
    {
        clock_face_set_pixel(i, normalize_colour(colour));
        clock_face_set_pixel(i + 1, normalize_colour(colour));
        colour.hue += hue_step_hour;
    }
    colour.hue = 0;
    for (int i = HOUR_LED_COUNT; i < LED_COUNT; i++)
    {
        clock_face_set_pixel(i, normalize_colour(colour));
        colour.hue += hue_step;
    }
    led_strip_refresh(led_strip);
}