// Compile the transparent original to RGB565 + coverage for the P4.
import Foundation
import CoreGraphics
import ImageIO
let uri=URL(fileURLWithPath:"ws7b/ex30-rear-elevated.png")
let src=CGImageSourceCreateWithURL(uri as CFURL,nil)!
let im=CGImageSourceCreateImageAtIndex(src,0,nil)!
let width=188, height=Int((Double(width*im.height)/Double(im.width)).rounded())
let ctx=CGContext(data:nil,width:width,height:height,bitsPerComponent:8,bytesPerRow:width*4,
    space:CGColorSpace(name:CGColorSpace.sRGB)!,bitmapInfo:CGImageAlphaInfo.premultipliedLast.rawValue)!
ctx.interpolationQuality = .high
ctx.draw(im,in:CGRect(x:0,y:0,width:width,height:height))
let pix=ctx.data!.assumingMemoryBound(to:UInt8.self)
var out="enum { CAR_W=\(width), CAR_H=\(height) };\nstatic const uint8_t car[] = {\n"
for i in 0..<(width*height) {
    let a=Int(pix[i*4+3])
    func rgb(_ c:Int)->Int { min(255, (Int(pix[i*4+c])*255+max(1,a)/2)/max(1,a)) }
    let color = (rgb(0)>>3)<<11 | (rgb(1)>>2)<<5 | rgb(2)>>3
    out += "\(color & 255),\(color>>8),\((a+8)/17),"
    if i%16 == 15 { out += "\n" }
}
try (out+"\n};\n").write(toFile:"ws7b/main/car.inc",atomically:true,encoding:.utf8)
