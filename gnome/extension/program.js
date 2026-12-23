// Name of the program of the focused window, as far as the Shell knows it; empty without one.
export function programName({desktopId, snapInstance, gtkAppId, wmClass}) {
    return snapInstance || desktopId?.replace(/\.desktop$/, '') || gtkAppId || wmClass || '';
}
