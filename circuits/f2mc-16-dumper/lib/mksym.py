# Generates the MB90549G / MB90F549G symbol (FPT-100P-M06 pin numbers).
P,I,O,B,W,PAS='power_in','input','output','bidirectional','power_in','passive'
left=[  # (number, name, type) ; None = gap
 (84,'VCC',P),(23,'VCC',P),(11,'VSS',P),(42,'VSS',P),(81,'VSS',P),(27,'C',PAS),None,
 (34,'AVCC',P),(35,'AVRH',PAS),(36,'AVRL',PAS),(37,'AVSS',P),None,
 (82,'X0',I),(83,'X1',O),(80,'X0A',I),(79,'X1A',O),None,
 (77,'~{RST}',I),(52,'~{HST}',I),(49,'MD0',I),(50,'MD1',I),(51,'MD2',I),None,
 (18,'P40/SOT0',B),(19,'P41/SCK0',B),(20,'P42/SIN0',B),(21,'P43/SIN1',B),(22,'P44/SCK1',B),(24,'P45/SOT1',B),(25,'P46/SOT2',B),(26,'P47/SCK2',B),None,
 (28,'P50/SIN2',B),(29,'P51/INT4',B),(30,'P52/INT5',B),(31,'P53/INT6',B),(32,'P54/INT7',B),(33,'P55/ADTG',B),(47,'P56/TIN0',B),(48,'P57/TOT0',B),None,
 (73,'P94/TX0',B),(74,'P95/RX0',B),(75,'P96/TX1',B),(76,'P97/RX1',B),(78,'PA0',B),None,
]+[(38+i,f'P6{i}/AN{i}',B) for i in range(4)]+[(43+i,f'P6{4+i}/AN{4+i}',B) for i in range(4)]
right=[(85+i,f'P0{i}/AD{i:02d}',B) for i in range(8)]+[None]+\
 [(93+i,f'P1{i}/AD{8+i:02d}',B) for i in range(8)]+[None]+\
 [(1+i,f'P2{i}/A{16+i}',B) for i in range(8)]+[None]+\
 [(9,'P30/ALE',B),(10,'P31/~{RD}',B),(12,'P32/~{WRL}/~{WR}',B),(13,'P33/~{WRH}',B),(14,'P34/HRQ',B),(15,'P35/~{HAK}',B),(16,'P36/RDY',B),(17,'P37/CLK',B)]+[None]+\
 [(53+i,f'P7{i}/IN{i}',B) for i in range(6)]+[(59,'P76/OUT2/IN6',B),(60,'P77/OUT3/IN7',B)]+[None]+\
 [(61,'P80/PPG0',B),(62,'P81/PPG1',B),(63,'P82/PPG2',B),(64,'P83/PPG3',B),(65,'P84/OUT0',B),(66,'P85/OUT1',B),(67,'P86/TIN1',B),(68,'P87/TOT1',B)]+[None]+\
 [(69+i,f'P9{i}/INT{i}',B) for i in range(4)]
nums=[p[0] for p in left+right if p]
assert sorted(nums)==list(range(1,101)),(len(nums),sorted(set(range(1,101))-set(nums)))
G=2.54; HW=20.32; L=5.08
rows=max(len(left),len(right)); top=0; bot=-(rows+1)*G
def pins(lst,x,ang):
    out=[];y=0
    for p in lst:
        y-=G
        if p is None: continue
        n,name,t=p
        hide = ''
        out.append(f'      (pin {t} line (at {x:.2f} {y:.2f} {ang}) (length {L})\n        (name "{name}" (effects (font (size 1.27 1.27))))\n        (number "{n}" (effects (font (size 1.27 1.27)))))')
    return out
body=pins(left,-HW-L,0)+pins(right,HW+L,180)
def sym(name,desc):
    return f'''  (symbol "{name}" (pin_names (offset 1.016)) (in_bom yes) (on_board yes)
    (property "Reference" "U" (at 0 {top+2.54:.2f} 0) (effects (font (size 1.27 1.27))))
    (property "Value" "{name}" (at 0 {bot-1.27:.2f} 0) (effects (font (size 1.27 1.27))))
    (property "Footprint" "Package_QFP:PQFP-100_14x20mm_P0.65mm" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
    (property "Datasheet" "Fujitsu MB90540/545 Series Hardware Manual CM44-10108, Fig. 1.5-1 (FPT-100P-M06)" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
    (property "Description" "{desc}" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
    (property "ki_keywords" "F2MC-16LX MB90540 Fujitsu Cypress microcontroller QFP-100" (at 0 0 0) (effects (font (size 1.27 1.27)) hide))
    (symbol "{name}_0_1"
      (rectangle (start {-HW:.2f} {top:.2f}) (end {HW:.2f} {bot:.2f})
        (stroke (width 0.254) (type default)) (fill (type background))))
    (symbol "{name}_1_1"
{chr(10).join(body)}
    )
  )
'''
out='(kicad_symbol_lib (version 20211014) (generator f2mc16_mksym)\n'
out+=sym("MB90549G","Fujitsu F2MC-16LX MCU, 256 KB mask ROM, 6 KB RAM, two clocks, QFP-100 0.65 mm (FPT-100P-M06). Same pinout as MB90F549G")
out+=sym("MB90F549G","Fujitsu F2MC-16LX MCU, 256 KB flash, 6 KB RAM, two clocks, QFP-100 0.65 mm (FPT-100P-M06). Same pinout as MB90549G")
out+=')\n'
open(__import__('os').path.join(__import__('os').path.dirname(__file__),'f2mc16.kicad_sym'),'w').write(out)
print(len(left),len(right),'rows',rows)
