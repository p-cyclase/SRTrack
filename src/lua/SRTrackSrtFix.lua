-- SRTrack standalone-SRT handler for GCMZDrops2.
--
-- This is the SRTrack Object (fix) variant of SRTrackSrt.lua.  Keep the
-- fallback rules identical: missing timestamps leave the source .srt for
-- SRTrack.aux2's SDK handler, which asks AviUtl2 to choose the Object length
-- and uses the actual drop position.

local M = {
  name = "SRTrack SRT Importer (fix)",
  priority = 1000,
}

local standalone_effect = "SRTrackObject(fix)"
local max_file_size = 16 * 1024 * 1024

local function extension(path)
  local ext = path:match("%.([^./\\]+)$")
  return ext and ext:lower() or nil
end

local function escape_alias_value(value)
  return value:gsub("[\r\n]", "")
end

local function srt_end_seconds(path)
  local file = io.open(path, "rb")
  if not file then return nil end
  local size = file:seek("end")
  if not size or size < 0 or size > max_file_size then
    file:close()
    return nil
  end
  file:seek("set", 0)
  local contents = file:read("*a")
  file:close()
  if not contents then return nil end

  local largest_ms = 0
  for line in contents:gmatch("[^\r\n]+") do
    local hours, minutes, seconds, milliseconds = line:match(
        "%-%->%s*(%d+):(%d+):(%d+)[,.](%d+)")
    if hours then
      local total = (((tonumber(hours) * 60 + tonumber(minutes)) * 60 +
          tonumber(seconds)) * 1000 + tonumber(milliseconds))
      if total > largest_ms then largest_ms = total end
    end
  end
  if largest_ms <= 0 then return nil end
  return largest_ms / 1000
end

local function append_standard_drawing(lines)
  table.insert(lines, "X=0.00")
  table.insert(lines, "Y=0.00")
  table.insert(lines, "Z=0.00")
  table.insert(lines, "Group=1")
  table.insert(lines, "中心X=0.00")
  table.insert(lines, "中心Y=0.00")
  table.insert(lines, "中心Z=0.00")
  table.insert(lines, "Group3=1")
  table.insert(lines, "X軸回転=0.00")
  table.insert(lines, "Y軸回転=0.00")
  table.insert(lines, "Z軸回転=0.00")
  table.insert(lines, "Group2=1")
  table.insert(lines, "拡大率=100.000")
  table.insert(lines, "縦横比=0.000")
  table.insert(lines, "透明度=0.00")
  table.insert(lines, "合成モード=通常")
end

local function write_alias(srt, duration, source_duration, project)
  if not project or not project.rate or not project.scale or
      project.rate <= 0 or project.scale <= 0 then
    return nil
  end
  local frame_count = math.max(1,
      math.ceil(duration * project.rate / project.scale))
  local alias = gcmz.create_temp_file("srtrack-srt.object")
  if not alias then return nil end
  local lines = {
    "[0]",
    "layer=1",
    "frame=0," .. (frame_count - 1),
    "[0.0]",
    "effect.name=" .. standalone_effect,
    "SRT ファイル=" .. escape_alias_value(srt),
    "全長=" .. string.format("%.3f", source_duration),
    "字幕プレビュー=1",
    "[0.1]",
    "effect.name=標準描画",
  }
  append_standard_drawing(lines)

  local file = io.open(alias, "wb")
  if not file then return nil end
  local ok = file:write(table.concat(lines, "\r\n"), "\r\n")
  file:close()
  return ok and alias or nil
end

function M.drag_enter(files, state)
  for _, file in ipairs(files) do
    if extension(file.filepath) == "srt" then return true end
  end
  return false
end

function M.drop(files, state)
  local project = gcmz.get_project_data()
  if not project then return end
  for index, file in ipairs(files) do
    if extension(file.filepath) == "srt" then
      local source_duration = srt_end_seconds(file.filepath)
      if source_duration then
        local alias = write_alias(file.filepath, source_duration, source_duration, project)
        if alias then
          files[index] = { filepath = alias, mimetype = "", temporary = true }
        end
      end
    end
  end
end

return M
