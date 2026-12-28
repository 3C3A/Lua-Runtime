local rsrc = require("rsrc")

local text, err = rsrc.readText("바나나.txt")

assert(text, tostring(err))

print("파일 크기:", #text)
print("파일 내용:")
print(text)