local Video = {}

function Video.PlayVideo(videoFileName, mute, skipable, subtitleFileName)
    local GlobalCore = require("GlobalCore")
    GlobalCore.playVideo(videoFileName, mute, skipable, subtitleFileName)
end

return Video
