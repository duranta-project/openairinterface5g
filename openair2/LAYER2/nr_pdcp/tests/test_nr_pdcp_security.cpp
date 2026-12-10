/* SPDX-License-Identifier: LicenseRef-CSSL-1.0 */

/* NEA/NIA of the PDCP entity against the published test data (TS 33.501 D.4):
 * - 128-NEA1: UEA2 test sets 1-5 of TS 35.217 (SAGE UEA2/UIA2 Document 3)
 * - 128-NEA2: 128-EEA2 test sets 1-6 of TS 33.401 C.1
 * - 128-NIA1: 128-EIA1 test sets of TS 33.401 C.4
 * - 128-NIA2: 128-EIA2 test sets of TS 33.401 C.2
 * 128-NEA3/128-NIA3 are not implemented.
 *
 * The ciphering API takes a length in bytes: for the sets whose length is not a
 * multiple of 8 the last byte is ciphered whole and only its first LENGTH % 8
 * bits are compared. The integrity API also takes a length in bytes and a MAC
 * over a bit string cannot be obtained from it, so only the byte-aligned
 * integrity sets are used: NIA1 sets 1, 4, 7 and NIA2 sets 2, 5, 8 (the others
 * have LENGTH 254, 511, 383, 2558 or 58 bits).
 *
 * The test sets give the 5-bit BEARER; the API takes the RB identity, BEARER + 1
 * (TS 38.323 5.8: BEARER = RB identity - 1). */

#include "gtest/gtest.h"
extern "C" {
#include "openair2/LAYER2/nr_pdcp/nr_pdcp_security_nea1.h"
#include "openair2/LAYER2/nr_pdcp/nr_pdcp_security_nea2.h"
#include "openair2/LAYER2/nr_pdcp/nr_pdcp_integrity_nia1.h"
#include "openair2/LAYER2/nr_pdcp/nr_pdcp_integrity_nia2.h"
#include "common/utils/LOG/log.h"
}
#include <cstdint>
#include <openssl/evp.h>
#include <string>
#include <vector>

typedef std::vector<uint8_t> bytes_t;

typedef struct {
  const char *name;
  const char *key;
  uint32_t count;
  int bearer;
  int direction;
  int bits;
  const char *plain;
  const char *cipher;
} cipher_vector_t;

typedef struct {
  const char *name;
  const char *key;
  uint32_t count;
  int bearer;
  int direction;
  int bits;
  const char *msg;
  const char *mac;
} mac_vector_t;

/* name, KEY, COUNT, BEARER, DIRECTION, LENGTH in bits, then the data, as in the test set tables */
// clang-format off
/* message of TS 33.401 C.2.8 and C.4.7 */
static const char *const long_msg =
    "00000000 00000000 01010101 01010101 E0958045 F3A0BBA4 E3968346 F0A3B8A7 "
    "C02A018A E6407652 26B987C9 13E6CBF0 83570016 CF83EFBC 61C08251 3E21561A "
    "427C009D 28C298EF ACE78ED6 D56C2D45 05AD032E 9C04DC60 E73A8169 6DA665C6 "
    "C48603A5 7B45AB33 221585E6 8EE31691 87FB0239 528632DD 656C807E A3248B7B "
    "46D002B2 B5C7458E B85B9CE9 5879E034 0859055E 3B0ABBC3 EACE8719 CAA80265 "
    "C97205D5 DC4BCC90 2FE18396 29ED7132 8A0F0449 F588557E 6898860E 042AECD8 "
    "4B2404C2 12C9222D A5BF8A89 EF679787 0CF50771 A60F66A2 EE628536 57ADDF04 "
    "CDDE07FA 414E11F1 2B4D81B9 B4E8AC53 8EA30666 688D881F 6C348421 992F31B9 "
    "4F8806ED 8FCCFF4C 9123B896 42527AD6 13B109BF 75167485 F1268BF8 84B4CD23 "
    "D29A0934 925703D6 34098F77 67F1BE74 91E708A8 BB949A38 73708AEF 4A36239E "
    "50CC0823 5CD5ED6B BE578668 A17B58C1 171D0B90 E813A9E4 F58A89D7 19B11042 "
    "D6360B1B 0F52DEB7 30A58D58 FAF46315 954B0A87 26914759 77DC88C0 D733FEFF "
    "54600A0C C1D0300A AAEB9457 2C6E95B0 1AE90DE0 4F1DCE47 F87E8FA7 BEBF77E1 "
    "DBC20D6B A85CB914 3D518B28 5DFA04B6 98BF0CF7 819F20FA 7A288EB0 703D995C "
    "59940C7C 66DE57A9 B70F8237 9B70E203 1E450FCF D2181326 FCD28D88 23BAAA80 "
    "DF6E0F44 35596475 39FD8907 C0FFD9D7 9C130ED8 1C9AFD9B 7E848C9F ED38443D "
    "5D380E53 FBDB8AC8 C3D3F068 76054F12 2461107D E92FEA09 C6F6923A 188D53AF "
    "E54A10F6 0E6E9D5A 03D996B5 FBC820F8 A637116A 27AD04B4 44A0932D D60FBD12 "
    "671C11E1 C0EC73E7 89879FAA 3D42C64D 20CD1252 742A3768 C25A9015 85888ECE "
    "E1E612D9 936B403B 0775949A 66CDFD99 A29B1345 BAA8D9D5 400C9102 4B0A6073 "
    "63B013CE 5DE9AE86 9D3B8D95 B0570B3C 2D391422 D32450CB CFAE9665 2286E96D "
    "EC1214A9 34652798 0A8192EA C1C39A3A AF6F1535 1DA6BE76 4DF89772 EC0407D0 "
    "6E4415BE FAE7C925 80DF9BF5 07497C8F 2995160D 4E218DAA CB02944A BF83340C "
    "E8BE1686 A960FAF9 0E2D90C5 5CC6475B ABC3171A 80A36317 4954955D 7101DAB1 "
    "6AE81791 67E21444 B443A9EA AA7C91DE 36D118C3 9D389F8D D4469A84 6C9A262B "
    "F7FA1848 7A79E8DE 11699E0B 8FDF557C B48719D4 53BA7130 56109B93 A218C896 "
    "75AC195F B4FB0663 9B379714 4955B3C9 327D1AEC 003D42EC D0EA98AB F19FFB4A "
    "F3561A67 E77C35BF 15C59C24 12DA881D B02B1BFB CEBFAC51 52BC99BC 3F1D15F7 "
    "71001B70 29FEDB02 8F8B852B C4407EB8 3F891C9C A733254F DD1E9EDB 56919CE9 "
    "FEA21C17 4072521C 18319A54 B5D4EFBE BDDF1D8B 69B1CBF2 5F489FCC 98137254 "
    "7CF41D00 8EF0BCA1 926F934B 735E090B 3B251EB3 3A36F82E D9B29CF4 CB944188 "
    "FA0E1E38 DD778F7D 1C9D987B 28D132DF B9731FA4 F4B41693 5BE49DE3 0516AF35 "
    "78581F2F 13F561C0 66336194 1EAB249A 4BC123F8 D15CD711 A956A1BF 20FE6EB7 "
    "8AEA2373 361DA042 6C79A530 C3BB1DE0 C99722EF 1FDE39AC 2B00A0A8 EE7C800A "
    "08BC2264 F89F4EFF E627AC2F 0531FB55 4F6D21D7 4C590A70 ADFAA390 BDFBB3D6 "
    "8E46215C AB187D23 68D5A71F 5EBEC081 CD3B20C0 82DBE4CD 2FACA287 73795D6B "
    "0C10204B 659A939E F29BBE10 88243624 429927A7 EB576DD3 A00EA5E0 1AF5D475 "
    "83B2272C 0C161A80 6521A16F F9B0A722 C0CF26B0 25D5836E 2258A4F7 D4773AC8 "
    "01E4263B C294F43D EF7FA870 3F3A4197 46352588 7652B0B2 A4A2A7CF 87F00914 "
    "871E2503 9113C7E1 618DA340 64B57A43 C463249F B8D05E0F 26F4A6D8 4972E7A9 "
    "05482414 5F91295C DBE39A6F 920FACC6 59712B46 A54BA295 BBE6A901 54E91B33 "
    "985A2BCD 420AD5C6 7EC9AD8E B7AC6864 DB272A51 6BC94C28 39B0A816 9A6BF58E "
    "1A0C2ADA 8C883B7B F497A491 71268ED1 5DDD2969 384E7FF4 BF4AAB2E C9ECC652 "
    "9CF629E2 DF0F08A7 7A65AFA1 2AA9B505 DF8B287E F6CC9149 3D1CAA39 076E28EF "
    "1EA028F5 118DE61A E02BB6AE FC3343A0 50292F19 9F401857 B2BEAD5E 6EE2A1F1 "
    "91022F92 78016F04 7791A9D1 8DA7D2A6 D27F2E0E 51C2F6EA 30E8AC49 A0604F4C "
    "13542E85 B68381B9 FDCFA0CE 4B2D3413 54852D36 0245C536 B612AF71 F3E77C90 "
    "95AE2DBD E504B265 733DABFE 10A20FC7 D6D32C21 CCC72B8B 3444AE66 3D65922D "
    "17F82CAA 2B865CD8 8913D291 A6589902 6EA13284 39723C19 8C36B0C3 C8D085BF "
    "AF8A320F DE334B4A 4919B44C 2B95F6E8 ECF73393 F7F0D2A4 0E60B1D4 06526B02 "
    "2DDC3318 10B1A5F7 C347BD53 ED1F105D 6A0D30AB A477E178 889AB2EC 55D558DE "
    "AB263020 4336962B 4DB5B663 B6902B89 E85B31BC 6AF50FC5 0ACCB3FB 9B57B663 "
    "29703137 8DB47896 D7FBAF6C 600ADD2C 67F936DB 037986DB 856EB49C F2DB3F7D "
    "A6D23650 E438F188 4041B013 119E4C2A E5AF37CC CDFB6866 0738B58B 3C59D1C0 "
    "24843747 2ABA1F35 CA1FB90C D714AA9F 635534F4 9E7C5BBA 81C2B6B3 6FDEE21C "
    "A27E347F 793D2CE9 44EDB23C 8C9B914B E10335E3 50FEB507 0394B7A4 A15C0CA1 "
    "20283568 B7BFC254 FE838B13 7A2147CE 7C113A3A 4D65499D 9E86B87D BCC7F03B "
    "BD3A3AB1 AA243ECE 5BA9BCF2 5F82836C FE473B2D 83E7A720 1CD0B96A 72451E86 "
    "3F6C3BA6 64A6D073 D1F7B5ED 990865D9 78BD3815 D06094FC 9A2ABA52 21C22D5A "
    "B996389E 3721E3AF 5F05BEDD C2875E0D FAEB3902 1EE27A41 187CBB45 EF40C3E7 "
    "3BC03989 F9A30D12 C54BA7D2 141DA8A8 75493E65 776EF35F 97DEBC22 86CC4AF9 "
    "B4623EEE 902F840C 52F1B8AD 658939AE F71F3F72 B9EC1DE2 1588BD35 484EA444 "
    "36343FF9 5EAD6AB1 D8AFB1B2 A303DF1B 71E53C4A EA6B2E3E 9372BE0D 1BC99798 "
    "B0CE3CC1 0D2A596D 565DBA82 F88CE4CF F3B33D5D 24E9C083 1124BF1A D54B7925 "
    "32983DD6 C3A8B7D0";

static const cipher_vector_t nea1_vectors[] = {
    {"set1",
     "2BD6459F82C5B300952C49104881FF48",
     0x72A4F20F, 0x0C, 1, 798,
     "7EC61272 743BF161 4726446A 6C38CED1 66F6CA76 EB543004 4286346C EF130F92 "
     "922B0345 0D3A9975 E5BD2EA0 EB55AD8E 1B199E3E C4316020 E9A1B285 E7627953 "
     "59B7BDFD 39BEF4B2 484583D5 AFE082AE E638BF5F D5A60619 3901A08F 4AB41AAB "
     "9B134880",
     "8CEBA629 43DCED3A 0990B06E A1B0A2C4 FB3CEDC7 1B369F42 BA64C1EB 6665E72A "
     "A1C9BB0D EAA20FE8 6058B8BA EE2C2E7F 0BECCE48 B52932A5 3C9D5F93 1A3A7C53 "
     "2259AF43 25E2A65E 3084AD5F 6A513B7B DDC1B65F 0AA0D97A 053DB55A 88C4C4F9 "
     "605E4140"},
    {"set2",
     "EFA8B2229E720C2A7C36EA55E9605695",
     0xE28BCF7B, 0x18, 0, 510,
     "10111231 E060253A 43FD3F57 E37607AB 2827B599 B6B1BBDA 37A8ABCC 5A8C550D "
     "1BFB2F49 4624FB50 367FA36C E3BC68F1 1CF93B15 10376B02 130F812A 9FA169D8",
     "E0DA15CA 8E2554F5 E56C9468 DC6C7C12 9C568AA5 032317E0 4E072964 6CABEFA6 "
     "89864C41 0F24F919 E61E3DFD FAD77E56 0DB0A9CD 36C34AE4 181490B2 9F5FA2FC"},
    {"set3",
     "5ACB1D644C0D51204EA5F1451010D852",
     0xFA556B26, 0x03, 1, 120,
     "AD9C441F 890B38C4 57A49D42 1407E8",
     "BA0F3130 0334C56B 52A7497C BAC046"},
    {"set4",
     "D3C5D592327FB11C4035C6680AF8C6D1",
     0x398A59B4, 0x05, 1, 253,
     "981BA682 4C1BFB1A B4854720 29B71D80 8CE33E2C C3C0B5FC 1F3DE8A6 DC66B1F0",
     "989B719C DC33CEB7 CF276A52 827CEF94 A56C40C0 AB9D81F7 A2A9BAC6 0E11C4B0"},
    {"set5",
     "6090EAE04C83706EECBF652BE8E36566",
     0x72A4F20F, 0x09, 0, 837,
     "40981BA6 824C1BFB 4286B299 783DAF44 2C099F7A B0F58D5C 8E46B104 F08F01B4 "
     "1AB48547 2029B71D 36BD1A3D 90DC3A41 B46D5167 2AC4C966 3A2BE063 DA4BC8D2 "
     "808CE33E 2CCCBFC6 34E1B259 060876A0 FBB5A437 EBCC8D31 C19E4454 318745E3 "
     "98764598 7A986F2C B0",
     "5892BBA8 8BBBCAAE AE769AA0 6B683D3A 17CC04A3 69881697 435E44FE D5FF9AF5 "
     "7B9E890D 4D5C6470 9885D48A E40690EC 043BAAE9 705796E4 A9FF5A4B 8D8B36D7 "
     "F3FE57CC 6CFD6CD0 05CD3852 A85E94CE 6BCD90D0 D07839CE 09733544 CA8E3508 "
     "43248550 922AC128 18"},
};

static const cipher_vector_t nea2_vectors[] = {
    {"set1",
     "D3C5D592327FB11C4035C6680AF8C6D1",
     0x398A59B4, 0x15, 1, 253,
     "981BA682 4C1BFB1A B4854720 29B71D80 8CE33E2C C3C0B5FC 1F3DE8A6 DC66B1F0",
     "E9FED8A6 3D155304 D71DF20B F3E82214 B20ED7DA D2F233DC 3C22D7BD EEED8E78"},
    {"set2",
     "2BD6459F82C440E0952C49104805FF48",
     0xC675A64B, 0x0C, 1, 798,
     "7EC61272 743BF161 4726446A 6C38CED1 66F6CA76 EB543004 4286346C EF130F92 "
     "922B0345 0D3A9975 E5BD2EA0 EB55AD8E 1B199E3E C4316020 E9A1B285 E7627953 "
     "59B7BDFD 39BEF4B2 484583D5 AFE082AE E638BF5F D5A60619 3901A08F 4AB41AAB "
     "9B134880",
     "59616053 53C64BDC A15B195E 288553A9 10632506 D6200AA7 90C4C806 C99904CF "
     "2445CC50 BB1CF168 A4967373 4E081B57 E324CE52 59C0E78D 4CD97B87 0976503C "
     "0943F2CB 5AE8F052 C7B7D392 239587B8 956086BC AB188360 42E2E6CE 42432A17 "
     "105C53D0"},
    {"set3",
     "0A8B6BD8D9B08B08D64E32D1817777FB",
     0x544D49CD, 0x04, 0, 310,
     "FD40A41D 370A1F65 74509568 7D47BA1D 36D2349E 23F64439 2C8EA9C4 9D40C132 "
     "71AFF264 D0F248",
     "75750D37 B4BBA2A4 DEDB3423 5BD68C66 45ACDAAC A48138A3 B0C471E2 A7041A57 "
     "6423D292 7287F0"},
    {"set4",
     "AA1F95AEA533BCB32EB63BF52D8F831A",
     0x72D8C671, 0x10, 1, 1022,
     "FB1B96C5 C8BADFB2 E8E8EDFD E78E57F2 AD81E741 03FC430A 534DCC37 AFCEC70E "
     "1517BB06 F27219DA E49022DD C47A068D E4C9496A 951A6B09 EDBDC864 C7ADBD74 "
     "0AC50C02 2F3082BA FD22D781 97C5D508 B977BCA1 3F32E652 E74BA728 576077CE "
     "628C535E 87DC6077 BA07D290 68590C8C B5F1088E 082CFA0E C961302D 69CF3D44",
     "DFB440AC B3773549 EFC04628 AEB8D815 6275230B DC690D94 B00D8D95 F28C4B56 "
     "307F60F4 CA55EBA6 61EBBA72 AC808FA8 C49E2678 8ED04A5D 606CB418 DE74878B "
     "9A22F8EF 29590BC4 EB57C9FA F7C41524 A885B897 9C423F2F 8F8E0592 A9879201 "
     "BE7FF977 7A162AB8 10FEB324 BA74C4C1 56E04D39 09720965 3AC33E5A 5F2D8864"},
    {"set5",
     "9618AE46891F86578EEBE90EF7A1202E",
     0xC675A64B, 0x0C, 1, 1245,
     "8DAA17B1 AE050529 C6827F28 C0EF6A12 42E93F8B 314FB18A 77F790AE 049FEDD6 "
     "12267FEC AEFC4501 74D76D9F 9AA7755A 30CD90A9 A5874BF4 8EAF70EE A3A62A25 "
     "0A8B6BD8 D9B08B08 D64E32D1 817777FB 544D49CD 49720E21 9DBF8BBE D33904E1 "
     "FD40A41D 370A1F65 74509568 7D47BA1D 36D2349E 23F64439 2C8EA9C4 9D40C132 "
     "71AFF264 D0F24841 D6465F09 96FF84E6 5FC517C5 3EFC3363 C38492A8",
     "919C8C33 D6678970 3D05A0D7 CE82A2AE AC4EE76C 0F4DA050 335E8A84 E7897BA5 "
     "DF2F36BD 513E3D0C 8578C7A0 FCF043E0 3AA3A39F BAAD7D15 BE074FAA 5D9029F7 "
     "1FB457B6 47834714 B0E18F11 7FCA1067 7945096C 8C5F326B A8D6095E B29C3E36 "
     "CF245D16 22AAFE92 1F7566C4 F5D644F2 F1FC0EC6 84DDB213 49747622 E209295D "
     "27FF3F95 623371D4 9B147C0A F486171F 22CD04B1 CBEB2658 223E6938"},
    {"set6",
     "54F4E2E04C83786EEC8FB5ABE8E36566",
     0xACA4F50F, 0x0B, 0, 3861,
     "40981BA6 824C1BFB 4286B299 783DAF44 2C099F7A B0F58D5C 8E46B104 F08F01B4 "
     "1AB48547 2029B71D 36BD1A3D 90DC3A41 B46D5167 2AC4C966 3A2BE063 DA4BC8D2 "
     "808CE33E 2CCCBFC6 34E1B259 060876A0 FBB5A437 EBCC8D31 C19E4454 318745E3 "
     "FA16BB11 ADAE2488 79FE52DB 2543E53C F445D3D8 28CE0BF5 C560593D 97278A59 "
     "762DD0C2 C9CD68D4 496A7925 08614014 B13B6AA5 1128C18C D6A90B87 978C2FF1 "
     "CABE7D9F 898A411B FDB84F68 F6727B14 99CDD30D F0443AB4 A6665333 0BCBA110 "
     "5E4CEC03 4C73E605 B4310EAA ADCFD5B0 CA27FFD8 9D144DF4 79275942 7C9CC1F8 "
     "CD8C8720 2364B8A6 87954CB0 5A8D4E2D 99E73DB1 60DEB180 AD0841E9 6741A5D5 "
     "9FE4189F 15420026 FE4CD121 04932FB3 8F735340 438AAF7E CA6FD5CF D3A195CE "
     "5ABE6527 2AF607AD A1BE65A6 B4C9C069 3234092C 4D018F17 56C6DB9D C8A6D80B "
     "88813861 6B681262 F954D0E7 71174878 0D92291D 86299972 DB741CFA 4F37B8B5 "
     "6CDB18A7 CA8218E8 6E4B4B71 6A4D0437 1FBEC262 FC5AD0B3 819B187B 97E55B1A "
     "4D7C19EE 24C8B4D7 723CFEDF 045B8ACA E4869517 D80E5061 5D9035D5 D9C5A40A "
     "F602280B 542597B0 CB18619E EB359257 59D195E1 00E8E4AA 0C38A3C2 ABE0F3D8 "
     "FF04F3C3 3C295069 C23694B5 BBEACDD5 42E28E8A 94EDB911 9F412D05 4BE1FA72 "
     "00B090",
     "5CB72C6E DC878F15 66E10253 AFC364C9 FA540D91 4DB94CBE E275D091 7CA6AF0D "
     "77ACB4EF 3BBE1A72 2B2EF5BD 1D4B8E2A A5024EC1 388A201E 7BCE7920 AEC61589 "
     "5F763A55 64DCC4C4 82A2EE1D 8BFECC44 98ECA83F BB75F9AB 530E0DAF BEDE2FA5 "
     "895B8299 1B6277C5 29E0F252 9D7F7960 6BE96706 296DEDFA 9D7412B6 16958CB5 "
     "63C678C0 2825C30D 0AEE77C4 C146D276 5412421A 808D13CE C819694C 75AD572E "
     "9B973D94 8B81A933 7C3B2A17 192E22C2 069F7ED1 162AF44C DEA81760 3665E807 "
     "CE40C8E0 DD9D6394 DC6E3115 3FE1955C 47AFB51F 2617EE0C 5E3B8EF1 AD7574ED "
     "343EDC27 43CC94C9 90E1F1FD 264253C1 78DEA739 C0BEFEEB CD9F9B76 D49C1015 "
     "C9FECF50 E53B8B52 04DBCD3E ED863855 DABCDCC9 4B31E318 02156885 5C8B9E52 "
     "A981957A 112827F9 78BA960F 1447911B 317B5511 FBCC7FB1 3AC153DB 74251117 "
     "E4861EB9 E83BFFFF C4EB7755 579038E5 7924B1F7 8B3E1AD9 0BAB2A07 871B72DB "
     "5EEF96C3 34044966 DB0C37CA FD1A89E5 646A3580 EB6465F1 21DCE9CB 88D85B96 "
     "CF23CCCC D4280767 BEE8EEB2 3D865246 1DB64931 03003BAF 89F5E182 61EA43C8 "
     "4A92EBFF FFE4909D C46C5192 F825F770 600B9602 C557B5F8 B431A79D 45977DD9 "
     "C41B863D A9E142E9 0020CFD0 74D6927B 7AB3B672 5D1A6F3F 98B9C9DA A8982AFF "
     "067828"},
};

static const mac_vector_t nia1_vectors[] = {
    {"set1",
     "2BD6459F82C5B300952C49104881FF48",
     0x38A6F056, 0x1F, 0, 88,
     "33323462 63393861 373479",
     "731F1165"},
    {"set4",
     "83FD23A244A74CF358DA3019F1722635",
     0x36AF6144, 0x0F, 1, 768,
     "35C68716 633C66FB 750C2668 65D53C11 EA05B1E9 FA49C839 8D48E1EF A5909D39 "
     "47902837 F5AE96D5 A05BC8D6 1CA8DBEF 1B13A4B4 ABFE4FB1 006045B6 74BB5472 "
     "9304C382 BE53A5AF 05556176 F6EAA2EF 1D05E4B0 83181EE6 74CDA5A4 85F74D7A",
     "BBA74492"},
    {"set7",
     "B3120FFDB2CF6AF4E73EAF2EF4EBEC69",
     0x296F393C, 0x0B, 1, 16448,
long_msg,
     "ABF3E651"},
};

static const mac_vector_t nia2_vectors[] = {
    {"set2",
     "D3C5D592327FB11C4035C6680AF8C6D1",
     0x398A59B4, 0x1A, 1, 64,
     "484583D5 AFE082AE",
     "B93787E6"},
    {"set5",
     "83FD23A244A74CF358DA3019F1722635",
     0x36AF6144, 0x0F, 1, 768,
     "35C68716 633C66FB 750C2668 65D53C11 EA05B1E9 FA49C839 8D48E1EF A5909D39 "
     "47902837 F5AE96D5 A05BC8D6 1CA8DBEF 1B13A4B4 ABFE4FB1 006045B6 74BB5472 "
     "9304C382 BE53A5AF 05556176 F6EAA2EF 1D05E4B0 83181EE6 74CDA5A4 85F74D7A",
     "E657E182"},
    {"set8",
     "B3120FFDB2CF6AF4E73EAF2EF4EBEC69",
     0x296F393C, 0x0B, 1, 16448,
long_msg,
     "EBD5CCB0"},
};
// clang-format on

/* hexadecimal, spaces ignored */
static bytes_t from_hex(const char *s)
{
  bytes_t out;
  std::string digits;
  for (; *s; s++)
    if (*s != ' ')
      digits += *s;
  EXPECT_EQ(digits.size() % 2, 0u);
  for (size_t i = 0; i + 1 < digits.size(); i += 2)
    out.push_back(std::stoi(digits.substr(i, 2), nullptr, 16));
  return out;
}

/* keeps the first 'bits' bits */
static bytes_t truncate_bits(bytes_t b, int bits)
{
  b.resize((bits + 7) / 8);
  if (bits % 8)
    b.back() &= 0xff << (8 - bits % 8);
  return b;
}

typedef struct {
  const char *name;
  stream_security_context_t *(*init)(unsigned char *key);
  void (*cipher)(stream_security_context_t *ctx, unsigned char *buffer, int length, int bearer, uint32_t count, int direction);
  void (*free_ctx)(stream_security_context_t *ctx);
  const cipher_vector_t *vectors;
  size_t n_vectors;
} cipher_algo_t;

typedef struct {
  const char *name;
  stream_security_context_t *(*init)(unsigned char *key);
  void (*integrity)(stream_security_context_t *ctx,
                    unsigned char *out,
                    unsigned char *buffer,
                    int length,
                    int bearer,
                    uint32_t count,
                    int direction);
  void (*free_ctx)(stream_security_context_t *ctx);
  const mac_vector_t *vectors;
  size_t n_vectors;
} mac_algo_t;

static const cipher_algo_t nea1 = {"NEA1",
                                   nr_pdcp_security_nea1_init,
                                   nr_pdcp_security_nea1_cipher,
                                   nr_pdcp_security_nea1_free_security,
                                   nea1_vectors,
                                   sizeof(nea1_vectors) / sizeof(nea1_vectors[0])};
static const cipher_algo_t nea2 = {"NEA2",
                                   nr_pdcp_security_nea2_init,
                                   nr_pdcp_security_nea2_cipher,
                                   nr_pdcp_security_nea2_free_security,
                                   nea2_vectors,
                                   sizeof(nea2_vectors) / sizeof(nea2_vectors[0])};
static const mac_algo_t nia1 = {"NIA1",
                                nr_pdcp_integrity_nia1_init,
                                nr_pdcp_integrity_nia1_integrity,
                                nr_pdcp_integrity_nia1_free_integrity,
                                nia1_vectors,
                                sizeof(nia1_vectors) / sizeof(nia1_vectors[0])};
static const mac_algo_t nia2 = {"NIA2",
                                nr_pdcp_integrity_nia2_init,
                                nr_pdcp_integrity_nia2_integrity,
                                nr_pdcp_integrity_nia2_free_integrity,
                                nia2_vectors,
                                sizeof(nia2_vectors) / sizeof(nia2_vectors[0])};

/* ciphers v.plain (decipher = false) or v.cipher (decipher = true) with ctx */
static bytes_t run_cipher(const cipher_algo_t *a, stream_security_context_t *ctx, const cipher_vector_t &v, bool decipher)
{
  bytes_t buf = from_hex(decipher ? v.cipher : v.plain);
  a->cipher(ctx, buf.data(), buf.size(), v.bearer + 1, v.count, v.direction);
  return truncate_bits(buf, v.bits);
}

static bytes_t run_mac(const mac_algo_t *a, stream_security_context_t *ctx, const mac_vector_t &v)
{
  bytes_t msg = from_hex(v.msg);
  bytes_t mac(4);
  a->integrity(ctx, mac.data(), msg.data(), v.bits / 8, v.bearer + 1, v.count, v.direction);
  return mac;
}

static stream_security_context_t *init_cipher(const cipher_algo_t *a, const cipher_vector_t &v)
{
  bytes_t key = from_hex(v.key);
  return a->init(key.data());
}

static stream_security_context_t *init_mac(const mac_algo_t *a, const mac_vector_t &v)
{
  bytes_t key = from_hex(v.key);
  return a->init(key.data());
}

typedef std::pair<const cipher_algo_t *, size_t> cipher_case_t;
typedef std::pair<const mac_algo_t *, size_t> mac_case_t;

static std::vector<cipher_case_t> cipher_cases()
{
  std::vector<cipher_case_t> c;
  for (const cipher_algo_t *a : {&nea1, &nea2})
    for (size_t i = 0; i < a->n_vectors; i++)
      c.push_back({a, i});
  return c;
}

static std::vector<mac_case_t> mac_cases()
{
  std::vector<mac_case_t> c;
  for (const mac_algo_t *a : {&nia1, &nia2})
    for (size_t i = 0; i < a->n_vectors; i++)
      c.push_back({a, i});
  return c;
}

class CipherVector : public ::testing::TestWithParam<cipher_case_t> {};
class MacVector : public ::testing::TestWithParam<mac_case_t> {};

TEST_P(CipherVector, CipherAndDecipher)
{
  const cipher_algo_t *a = GetParam().first;
  const cipher_vector_t &v = a->vectors[GetParam().second];
  stream_security_context_t *ctx = init_cipher(a, v);

  EXPECT_EQ(run_cipher(a, ctx, v, false), truncate_bits(from_hex(v.cipher), v.bits));

  /* a message of another length in between must leave no keystream state behind */
  unsigned char other[17] = {0};
  a->cipher(ctx, other, sizeof(other), v.bearer + 1, v.count + 1, v.direction);

  EXPECT_EQ(run_cipher(a, ctx, v, true), truncate_bits(from_hex(v.plain), v.bits));
  a->free_ctx(ctx);
}

/* NEA2 is AES-128-CTR with the IV COUNT | BEARER | DIRECTION | 0 (TS 33.501
 * D.4.3); bearer is the RB ID, 1 to 32, and the IV holds RB ID - 1 */
TEST(nea2, every_bearer)
{
  uint8_t key[16];
  for (int i = 0; i < 16; i++)
    key[i] = i * 17;
  stream_security_context_t *ctx = nr_pdcp_security_nea2_init(key);
  for (int bearer = 1; bearer <= 32; bearer++) {
    uint8_t iv[16] = {0x12, 0x34, 0x56, 0x78, (uint8_t)((bearer - 1) << 3 | 1 << 2)};
    uint8_t plain[40];
    for (int i = 0; i < 40; i++)
      plain[i] = i;
    uint8_t expected[40];
    int len;
    EVP_CIPHER_CTX *aes = EVP_CIPHER_CTX_new();
    EVP_EncryptInit_ex(aes, EVP_aes_128_ctr(), NULL, key, iv);
    EVP_EncryptUpdate(aes, expected, &len, plain, sizeof(plain));
    EVP_CIPHER_CTX_free(aes);

    nr_pdcp_security_nea2_cipher(ctx, plain, sizeof(plain), bearer, 0x12345678, 1);
    EXPECT_EQ(bytes_t(plain, plain + 40), bytes_t(expected, expected + 40)) << "bearer " << bearer;
  }
  nr_pdcp_security_nea2_free_security(ctx);
}

TEST_P(MacVector, Mac)
{
  const mac_algo_t *a = GetParam().first;
  const mac_vector_t &v = a->vectors[GetParam().second];
  stream_security_context_t *ctx = init_mac(a, v);

  EXPECT_EQ(run_mac(a, ctx, v), from_hex(v.mac));
  /* same input, same context: the MAC does not depend on earlier calls */
  EXPECT_EQ(run_mac(a, ctx, v), from_hex(v.mac));
  a->free_ctx(ctx);
}

/* a context made with a new key gives the new key's output, whether the old
 * context is still alive or was freed before */
TEST_P(CipherVector, KeyChange)
{
  const cipher_algo_t *a = GetParam().first;
  const cipher_vector_t &v = a->vectors[GetParam().second];
  const cipher_vector_t &w = a->vectors[(GetParam().second + 1) % a->n_vectors];
  ASSERT_STRNE(v.key, w.key);

  stream_security_context_t *old_ctx = init_cipher(a, w);
  EXPECT_EQ(run_cipher(a, old_ctx, w, false), truncate_bits(from_hex(w.cipher), w.bits));
  stream_security_context_t *ctx = init_cipher(a, v);
  EXPECT_EQ(run_cipher(a, ctx, v, false), truncate_bits(from_hex(v.cipher), v.bits));
  EXPECT_EQ(run_cipher(a, old_ctx, w, false), truncate_bits(from_hex(w.cipher), w.bits));
  a->free_ctx(old_ctx);
  EXPECT_EQ(run_cipher(a, ctx, v, false), truncate_bits(from_hex(v.cipher), v.bits));
  a->free_ctx(ctx);

  ctx = init_cipher(a, w);
  EXPECT_EQ(run_cipher(a, ctx, w, false), truncate_bits(from_hex(w.cipher), w.bits));
  a->free_ctx(ctx);
}

TEST_P(MacVector, KeyChange)
{
  const mac_algo_t *a = GetParam().first;
  const mac_vector_t &v = a->vectors[GetParam().second];
  const mac_vector_t &w = a->vectors[(GetParam().second + 1) % a->n_vectors];
  ASSERT_STRNE(v.key, w.key);

  stream_security_context_t *old_ctx = init_mac(a, w);
  EXPECT_EQ(run_mac(a, old_ctx, w), from_hex(w.mac));
  stream_security_context_t *ctx = init_mac(a, v);
  EXPECT_EQ(run_mac(a, ctx, v), from_hex(v.mac));
  EXPECT_EQ(run_mac(a, old_ctx, w), from_hex(w.mac));
  a->free_ctx(old_ctx);
  EXPECT_EQ(run_mac(a, ctx, v), from_hex(v.mac));
  a->free_ctx(ctx);

  ctx = init_mac(a, w);
  EXPECT_EQ(run_mac(a, ctx, w), from_hex(w.mac));
  a->free_ctx(ctx);
}

template <typename T>
static std::string case_name(const ::testing::TestParamInfo<T> &info)
{
  return std::string(info.param.first->name) + "_" + info.param.first->vectors[info.param.second].name;
}

INSTANTIATE_TEST_SUITE_P(TestSets, CipherVector, ::testing::ValuesIn(cipher_cases()), case_name<cipher_case_t>);
INSTANTIATE_TEST_SUITE_P(TestSets, MacVector, ::testing::ValuesIn(mac_cases()), case_name<mac_case_t>);

int main(int argc, char **argv)
{
  logInit();
  set_glog(OAILOG_DISABLE);
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
