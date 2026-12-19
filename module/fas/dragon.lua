-- FAS-rs API v4. Report actual callbacks rather than treating a live PID
-- or the first frame as evidence that frequency control has begun.
API_VERSION = 4
function load_fas() log_info("dragon:sample") end
function unload_fas() log_info("dragon:idle") end
function init_cpu_freq() log_info("dragon:active") end
function reset_cpu_freq() log_info("dragon:reset") end
function target_fps_change(fps) log_info("dragon:target=" .. tostring(fps)) end
