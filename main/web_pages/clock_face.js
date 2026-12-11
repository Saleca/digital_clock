let colour_pickers = {
    hours: { label: 'Horas', h: 180, s: 100, v: 100, r: true },
    minutes: { label: 'Minutos', h: 180, s: 100, v: 100, r: true },
    seconds: { label: 'Segundos', h: 180, s: 0, v: 50, r: true },
    cardinal: { label: 'Fundo (Cardinal)', h: 0, s: 100, v: 50, r: true },
    ordinal: { label: 'Fundo (Ordinal)', h: 30, s: 100, v: 25, r: true },
    fraction: { label: 'Fundo (Fração)', h: 0, s: 0, v: 0, r: false },
};

const preview_colours_button = document.getElementById('preview-colours-btn');

const brightness_day_slider = document.getElementById('day-brightness');
const brightness_day_value = document.getElementById('day-val');

const brightness_night_slider = document.getElementById('night-brightness');
const brightness_night_value = document.getElementById('night-val');

let previewed = false;

function hsv2hex(h, s, v) {
    const sN = s / 100, vN = v / 100;
    const c = vN * sN;
    const x = c * (1 - Math.abs((h / 60) % 2 - 1));
    const m = vN - c;
    let r = 0, g = 0, b = 0;
    if (h < 60) { r = c; g = x; b = 0; }
    else if (h < 120) { r = x; g = c; b = 0; }
    else if (h < 180) { r = 0; g = c; b = x; }
    else if (h < 240) { r = 0; g = x; b = c; }
    else if (h < 300) { r = x; g = 0; b = c; }
    else { r = c; g = 0; b = x; }
    const toHex = n => Math.round((n + m) * 255).toString(16).padStart(2, '0');
    return '#' + toHex(r) + toHex(g) + toHex(b);
}

function change_sliders_visibility(key, state) {
    const colour_picker = colour_pickers[key];
    const visibility = document.getElementById('visibility-' + key);
    if (!visibility) {
        return;
    }
    if (!state) {
        visibility.src = "visibility_on.svg";
        visibility.title = "mostrar";
        document.getElementById('swatch-' + key).style.background = '#0000';
    }
    else {
        visibility.src = "visibility_off.svg";
        visibility.title = "ignorar";
    }
    document.getElementById('hue-' + key).hidden = !state;
    document.getElementById('saturation-' + key).hidden = !state;
    document.getElementById('brightness-' + key).hidden = !state;
}

function render_colour_picker(key) {
    const colour_picker = colour_pickers[key];
    change_sliders_visibility(key, colour_picker.r);
    if (!colour_picker.r) {
        return;
    }
    const hex = hsv2hex(colour_picker.h, colour_picker.s, colour_picker.v);
    //console.log(`render ${key}: h=${colour_picker.h} s=${colour_picker.s} v=${colour_picker.v} -> mode=${mode} hex=${hex}`);

    document.getElementById('swatch-' + key).style.background = hex;
    const v = colour_picker.v < 20 ? 20 : colour_picker.v;
    const s = colour_picker.s < 20 ? 20 : colour_picker.s;
    const whiteness = (100 - s) * (v / 100);
    const blackness = 100 - v;
    document.getElementById('hue-' + key).style.background = `linear-gradient(to right, hwb(0 ${whiteness}% ${blackness}%), hwb(60 ${whiteness}% ${blackness}%), hwb(120 ${whiteness}% ${blackness}%), hwb(180 ${whiteness}% ${blackness}%), hwb(240 ${whiteness}% ${blackness}%), hwb(300 ${whiteness}% ${blackness}%), hwb(0 ${whiteness}% ${blackness}%))`;
    document.getElementById('hue-' + key).value = colour_picker.h;

    document.getElementById('saturation-' + key).style.background = `linear-gradient(to right, hsl(0,0%,${v}%), ${hsv2hex(colour_picker.h, 100, v)})`;
    document.getElementById('saturation-' + key).value = colour_picker.s;

    document.getElementById('brightness-' + key).style.background = `linear-gradient(to right, black, ${hsv2hex(colour_picker.h, colour_picker.s, 100)})`;
    document.getElementById('brightness-' + key).value = colour_picker.v;

}

function remove_preview_mode() {
    //TODO: handle changes before preview request sets "preview=true" 
    if (previewed) {
        previewed = false;
        preview_colours_button.textContent = 'Pre-visualizar';
        preview_colours_button.classList.remove('save-state');
    }
}

const GAMMA = 2.2;
function brightness_from_slider_convertion(brightness) {
    return brightness === 0 ? 0 : Math.max(1, Math.round(100 * (brightness / 100) ** GAMMA));
}
function brightness_to_slider_convertion(brightness) {
    return Math.round(100 * (brightness / 100) ** (1 / GAMMA));
}
const SNAPPED = Array.from({ length: 101 }, (_, pos) =>
    brightness_to_slider_convertion(brightness_from_slider_convertion(pos)));

async function preview_colours() {
    preview_colours_button.disabled = true;
    try {
        if (!previewed) {
            const r = await fetch(routes.post_clock_preview, {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify({
                    hours_hsv: { h: colour_pickers.hours.h, s: colour_pickers.hours.s, v: brightness_from_slider_convertion(colour_pickers.hours.v) },
                    minutes_hsv: { h: colour_pickers.minutes.h, s: colour_pickers.minutes.s, v: brightness_from_slider_convertion(colour_pickers.minutes.v) },

                    seconds_hsv: { h: colour_pickers.seconds.h, s: colour_pickers.seconds.s, v: brightness_from_slider_convertion(colour_pickers.seconds.v) },
                    seconds_render: colour_pickers.seconds.r,

                    cardinal_hsv: { h: colour_pickers.cardinal.h, s: colour_pickers.cardinal.s, v: brightness_from_slider_convertion(colour_pickers.cardinal.v) },
                    cardinal_render: colour_pickers.cardinal.r,
                    ordinal_hsv: { h: colour_pickers.ordinal.h, s: colour_pickers.ordinal.s, v: brightness_from_slider_convertion(colour_pickers.ordinal.v) },
                    ordinal_render: colour_pickers.ordinal.r,
                    fraction_hsv: { h: colour_pickers.fraction.h, s: colour_pickers.fraction.s, v: brightness_from_slider_convertion(colour_pickers.fraction.v) },
                    fraction_render: colour_pickers.fraction.r,

                    day_brightness: brightness_from_slider_convertion(parseInt(brightness_day_slider.value, 10)),
                    night_brightness: brightness_from_slider_convertion(parseInt(brightness_night_slider.value, 10)),
                }),
            });
            if (!r.ok) throw new Error('error ' + r.status);

            previewed = true;
            preview_colours_button.textContent = 'Guardar';
            preview_colours_button.classList.add('save-state');
            feedback('colour', true, 'dispositivo atualizado, para gravar clica outra vez');
        } else {
            const r = await fetch(routes.post_clock_save, { method: 'POST' });
            if (!r.ok) throw new Error('error ' + r.status);

            feedback('colour', true, 'guardado');
            preview_colours_button.textContent = 'Pre-visualizar';
            preview_colours_button.classList.remove('save-state');
            previewed = false;
        }
    } catch (e) {
        feedback('colour', false, e.message || 'dispositivo fora de alcance');
    } finally {
        preview_colours_button.disabled = false;
    }
}

Object.keys(colour_pickers).forEach(key => {
    const colour_picker = colour_pickers[key];
    const visibility = document.getElementById('visibility-' + key);
    if (visibility) {
        visibility.addEventListener('click', () => {
            colour_picker.r = !colour_picker.r;
            render_colour_picker(key);
            remove_preview_mode();
        });
    }

    document.getElementById('hue-' + key).addEventListener('input', (e) => {
        colour_picker.h = parseInt(e.target.value, 10);
        render_colour_picker(key);
        remove_preview_mode();
    });

    document.getElementById('saturation-' + key).addEventListener('input', (e) => {
        colour_picker.s = parseInt(e.target.value, 10);
        render_colour_picker(key);
        remove_preview_mode();
    });

    document.getElementById('brightness-' + key).addEventListener('input', (e) => {
        colour_picker.v = SNAPPED[parseInt(e.target.value, 10)];
        render_colour_picker(key);
        remove_preview_mode();
    });

    render_colour_picker(key);
});

brightness_day_slider.addEventListener('input', () => {
    brightness_day_slider.value = SNAPPED[parseInt(brightness_day_slider.value, 10)];
    const day = parseInt(brightness_day_slider.value, 10);
    const night = parseInt(brightness_night_slider.value, 10);
    if (day < night) {
        brightness_night_slider.value = day;
        brightness_night_value.textContent = day;
    }
    brightness_day_value.textContent = day;
    remove_preview_mode();
});

brightness_night_slider.addEventListener('input', () => {
    brightness_night_slider.value = SNAPPED[parseInt(brightness_night_slider.value, 10)];
    const day = parseInt(brightness_day_slider.value, 10);
    const night = parseInt(brightness_night_slider.value, 10);
    if (night > day) {
        brightness_day_slider.value = night;
        brightness_day_value.textContent = night;
    }
    brightness_night_value.textContent = night;
    remove_preview_mode();
});

fetch(routes.get_clock)
    .then(res => {
        if (!res.ok) {
            throw new Error('error ' + res.status);
        }
        return res.json();
    })
    .then(data => {
        Object.keys(colour_pickers).forEach(key => {
            const hsv = data[key + '_hsv'];
            colour_pickers[key].h = hsv.h;
            colour_pickers[key].s = hsv.s;
            colour_pickers[key].v = brightness_to_slider_convertion(hsv.v);
            colour_pickers[key].r = data[key + '_render'] ?? true;

            render_colour_picker(key);
        });


        brightness_day_slider.value = brightness_to_slider_convertion(data.day_brightness);
        brightness_day_value.textContent = brightness_day_slider.value;

        brightness_night_slider.value = brightness_to_slider_convertion(data.night_brightness);
        brightness_night_value.textContent = brightness_night_slider.value;
        feedback('colour', true, 'loaded colours');
    })
    .catch(err => {
        feedback('colour', false, 'could not load current settings');
    });

//keep a copy of this default to allow reset since clock will only store current face (even if preview)