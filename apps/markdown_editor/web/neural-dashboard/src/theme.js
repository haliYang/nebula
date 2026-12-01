const mediaBase =
  "qrc:/markdown-editor/resources/relationship-graph/media/";

export const T = {
  kinds: {
    core: "#ecd9a6",
    folder: "#d9b6c1",
    note: "#a9dccb",
    ghost: "#70746f"
  },
  modules: {
    out: {color: "#ecd9a6", filter: "hue-rotate(8deg) saturate(.9)"},
    in: {color: "#a9dccb", filter: "hue-rotate(118deg) saturate(1)"},
    deep: {color: "#c0b8ef", filter: "hue-rotate(215deg) saturate(1.1)"},
    loose: {color: "#98a6a1", filter: "saturate(.45) brightness(1.1)"},
    all: {color: "#acd6e8", filter: "hue-rotate(158deg) saturate(1.05)"}
  },
  media: {
    orb: `${mediaBase}orb.mp4`,
    orbPoster: `${mediaBase}orb.jpg`,
    jelly: `${mediaBase}jellyfish.mp4`,
    jellyPoster: `${mediaBase}jellyfish.jpg`
  },
  pulse: {out: ["#fffaf0", "#ecd39e"], in: ["#ffffff", "#e3b3c4"]},
  ring: ["#ecd9a6", "#c9cac5"],
  logo: ["#7d7f7c", "#d8d9d6", "#ecd9a6", "#a9aba7"],
  mini: {
    glow0: "#ffffff",
    core: "#c9d6e0",
    dot: "#f2f4f5",
    mutual: "#ecd39e",
    pulseOut: "#ffffff",
    pulseIn: "#e3b3c4"
  },
  dust: ["236,236,232", "230,207,152", "200,205,210", "255,255,255"],
  canvas: {
    additive: true,
    mutual: "236,206,146",
    mutualIn: "232,176,196",
    wiki: "172,224,206",
    link: "205,208,204",
    pulseOne: "190,230,215",
    label: "#e6e7e3",
    spark: ["200,205,210", "225,228,232", "255,236,200"],
    glow: "66",
    light: "#ffffff"
  }
};
