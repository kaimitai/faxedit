#include "common/klib/Asm6502.h"
#include "fe/Config.h"
#include "fe/ROM_Manager.h"
#include "fh/GeneralHack.h"
#include "fh/HackManager.h"
#include "fh/fh_constants.h"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
	constexpr word ORG{0xfcce};
	void require(bool ok, const std::string& why) { if (!ok) throw std::runtime_error(why); }
	std::size_t off(byte bank, word cpu) { return klib::Asm6502::get_file_offset(bank,cpu); }
	void put(std::vector<byte>& rom, byte bank, word cpu, std::initializer_list<byte> bytes) {
		auto at{off(bank,cpu)}; for (byte b : bytes) rom.at(at++)=b;
	}
	std::vector<byte> fixture() {
		std::vector<byte> rom(0x40010,0xff);
		const byte header[]{'N','E','S',0x1a,16,0,0x10,0,0,0,0,0,0,0,0,0};
		for (int i{0};i<16;++i) rom[i]=header[i];
		put(rom,14,0x8897,{0x9d,0x44,3}); put(rom,14,0x8203,{0x9d,0x44,3});
		put(rom,15,0xc134,{0x9d,0xcc,2}); put(rom,15,0xc238,{0x9d,0x44,3});
		put(rom,15,0xdb6e,{0x20,0x16,0xe0}); put(rom,15,0xc9af,{0xa9,7,0x8d,0x14,0x40});
		put(rom,15,0xc9de,{0x8d,1,0x20,0xa5,0x5a});
		put(rom,15,0xf845,{0x9d,0,5,0xe8,0x60});
		put(rom,15,0xf859,{0x85,0xde,0x86,0xdf,0x84,0xe0,0x68,0x85,0xec});
		put(rom,15,0xe016,{0xa5,0x24,0xd0,4,0xa5,0x63,0xf0,0x0c});
		put(rom,15,0xc235,{0xb9,0xa9,0xb5});
		for (int i{0};i<101;++i) rom[off(14,0xb5a9)+i]=17;
		return rom;
	}
	// the editor's expansion appends banks 16 to 31 and declares 32 banks
	std::vector<byte> expanded(std::vector<byte> rom) { rom.resize(0x80010,0xff); rom[4]=0x20; return rom; }
	std::vector<byte> regional(const std::string& region) {
		auto rom{fixture()};
		if(region=="jp") {
			put(rom,15,0xf90d,{0x9d,0,5,0xe8,0x60});
			put(rom,15,0xf921,{0x85,0xde,0x86,0xdf,0x84,0xe0,0x68,0x85,0xec});
		} else if(region!="us") put(rom,15,0xf859,{0x85,0xe2,0x86,0xe3,0x84,0xe4,0x68,0x85,0xec});
		return rom;
	}
	fe::Config config(const std::vector<byte>& rom,const std::string& region="us") {
		fe::Config cfg; cfg.load_definitions(EOE_TEST_CONFIG_PATH,""); cfg.set_region(region);
		cfg.load_config_data(EOE_TEST_CONFIG_PATH,"",rom); return cfg;
	}
	std::size_t install(std::vector<byte>& rom,const std::string& spec,word org=ORG,
		std::size_t end=0xffe0,const std::string& region="us") {
		return fh::HackManager{}.install_general_hacks(config(rom,region),rom,15,org,end,
			fh::filter_general_hacks(15,fh::parse_general_hacks(spec)),nullptr).bank_used;
	}
	void refused(std::vector<byte> rom,const std::string& spec,word org=ORG,
		std::size_t end=0xffe0,const std::string& region="us") {
		const auto before{rom}; bool threw{false};
		try { install(rom,spec,org,end,region); } catch(const std::exception&) { threw=true; }
		require(threw,"expected refusal: "+spec+" / "+region);
		require(rom==before,"refused install changed ROM");
	}
	// sram=true puts the renderer and then the frontend in the sram code area.
	// the backing copy is the plain build's bank 9 renderer and bank 15 frontend
	// with every address inside them moved to sram, and the far call replaced by
	// a call to the renderer. the rom changes only at the hooks, the shared
	// 9-byte trampoline, its call at game init and the backing bank.
	void require_sram_backing(const std::string& spec,std::size_t body) {
		constexpr word SRAM_CODE{0x6806};
		constexpr std::size_t FRONT{95}, CALL{82}, TRAMPOLINE{9};
		const word init{fh::ROM::Game_Init_JSR_Game_InitScreenAndMusic};
		const std::initializer_list<std::pair<byte,word>> hooks{{14,0x8897},{14,0x8203},{15,0xc134},{15,0xc238},{15,0xdb6e}};
		struct Layout { std::string region; bool expand; byte bank; word addr; };
		for(const Layout& layout : {Layout{"us",false,9,0xa700},Layout{"us-512",true,27,0x8000}}) {
			auto plain{fixture()}; install(plain,spec);
			const auto source{layout.expand?expanded(fixture()):fixture()};
			auto rom{source}; const auto cfg{config(rom,layout.region)};
			fh::HackManager manager; manager.init_sram_state(cfg);
			const auto usage{manager.install_general_hacks(cfg,rom,15,ORG,0xffe0,
				fh::filter_general_hacks(15,fh::parse_general_hacks(spec+" sram=true")),nullptr)};
			const std::string what{layout.region+": "+spec};
			require(usage.sram_used==body+FRONT-3,"sram size differs: "+what);
			require(usage.bank_used==TRAMPOLINE,"sram install kept code in bank 15: "+what);
			const word front{static_cast<word>(SRAM_CODE+body)};
			const auto at=[](const std::vector<byte>& r,std::size_t o){return static_cast<word>(r[o]|(r[o+1]<<8));};
			const auto same=[&](std::size_t from,std::size_t to,std::size_t n,word lo,std::size_t size,word moved) {
				for(std::size_t i{0};i<n;++i) if(plain[from+i]!=rom[to+i]) {
					const word a{at(plain,from+i)};
					require(i+1<n && a>=lo && a<lo+size && at(rom,to+i)==a-lo+moved,"sram copy differs outside a moved address: "+what);
					++i;
				}
			};
			const auto backing{off(layout.bank,layout.addr)};
			same(off(9,0x8000),backing,body,0x8000,body,SRAM_CODE);
			same(off(15,ORG),backing+body,CALL,ORG,FRONT,front);
			require(rom[backing+body+CALL]==0x20 && at(rom,backing+body+CALL+1)==SRAM_CODE,"frontend does not call the renderer: "+what);
			same(off(15,ORG)+CALL+6,backing+body+CALL+3,FRONT-CALL-6,ORG,FRONT,front);
			for(const auto& [bank,cpu] : hooks)
				require(rom[off(bank,cpu)]==0x20 && at(rom,off(bank,cpu)+1)==at(plain,off(bank,cpu)+1)-ORG+front,
					"hook does not enter the sram frontend: "+what);
			for(std::size_t i{0};i<rom.size();++i) if(rom[i]!=source[i]) {
				bool owned{i>=backing && i<off(layout.bank,0x8000)+0x4000};
				owned=owned || (i>=off(15,ORG) && i<off(15,ORG)+TRAMPOLINE) || (i>=off(15,init) && i<off(15,init)+3);
				for(const auto& [bank,cpu] : hooks) owned=owned || (i>=off(bank,cpu) && i<off(bank,cpu)+3);
				require(owned,"sram install wrote outside its ranges: "+what);
			}
		}
		refused(fixture(),spec+" sram=true");
	}
}

int main() {
	try {
		const auto source{fixture()};
		for(bool names : {false,true}) for(bool persistent : {false,true}) {
			const std::string spec{std::string{"AtlasDevEnemyHud names="}+(names?"true":"false")+
				" visibility="+(persistent?"always":"timed")};
			const std::size_t size{static_cast<std::size_t>((names?3187:1577)-(persistent?5:0))};
			for(word org : {ORG,word{0xfd40}}) {
				auto rom{source}; require(install(rom,spec,org)==95,"fixed allocation changed");
				require(rom[off(9,0x8000)+size]==0xff,"body exceeded expected size");
				require(rom[off(15,org)+95]==0xff,"fixed code exceeded expected size");
				require(rom[off(14,0x8897)]==0x20,"sword observer absent");
				require(rom[off(14,0x8897)+1]==(org&255),"fixed relocation absent");
				require(rom[off(14,0x8897)+2]==(org>>8),"fixed relocation high byte absent");
				for(std::size_t i{0};i<rom.size();++i) if(rom[i]!=source[i]) {
					bool owned{i>=off(9,0x8000) && i<off(9,0x8000)+size};
					owned=owned || (i>=off(15,org) && i<off(15,org)+95);
					for(auto at : {off(14,0x8897),off(14,0x8203),off(15,0xc134),off(15,0xc238),off(15,0xdb6e)})
						owned=owned || (i>=at && i<at+3);
					require(owned,"write outside owned ranges");
				}
				refused(rom,spec,org);
			}
			require_sram_backing(spec,size);
		}
		for(const auto& spec : {"AtlasDevEnemyHud names=maybe","AtlasDevEnemyHud visibility=nearest",
			"AtlasDevEnemyHud mode=unknown","AtlasDevEnemyHud typo=1",
			"AtlasDevEnemyHud names=maybe mode=vanilla","AtlasDevEnemyHud visibility=bad mode=vanilla",
			"AtlasDevEnemyHud,AtlasDevEnemyHud","AtlasDevEnemyHud,AtlasDevEnemyStats"})
			refused(source,spec);
		// the hud keeps $04ef-$04f5, clear of the scheduler and its roles
		{
			auto rom{source}; install(rom,"AtlasDevEnemyHud");
			std::vector<std::pair<std::size_t,std::size_t>> owned{{off(9,0x8000),3187},{off(15,ORG),95}};
			for(word ram{0x04e2};ram<=0x04f5;++ram) {
				bool used{false};
				for(const auto& [at,size] : owned) for(std::size_t i{at};i+2<at+size;++i)
					used=used || (rom[i+1]==(ram&255) && rom[i+2]==(ram>>8));
				require(used==(ram>=0x04ef),"hud ram at the wrong address");
			}
		}
		// after the scheduler roles the body takes the next free bank 9 bytes, so later
		// placements stay below $a000, where scripts write tilemap changes
		{
			const std::string roles{"AtlasDevFrameScheduler,AtlasDevDayNightCycle,AtlasDevInfectedTint,AtlasDevTimeOfDay"};
			auto plain{source}; install(plain,roles);
			auto rom{source}; install(rom,roles+",AtlasDevEnemyHud");
			for(std::size_t i{0};i<rom.size();++i)
				if(plain[i]!=source[i]) require(rom[i]==plain[i],"hud overwrote a role");
			const auto main{static_cast<word>(rom[off(15,0xdb6e)+1]|rom[off(15,0xdb6e)+2]<<8)};
			const auto call{off(15,main)+9};
			require(rom[call]==0x20 && rom[call+1]==0x59 && rom[call+2]==0xf8 && rom[call+3]==9,"hud far call moved");
			const word body{static_cast<word>((rom[call+4]|rom[call+5]<<8)+1)};
			require(rom[off(9,body)-1]!=0xff && rom[off(9,body)]!=0xff,"hud body does not follow the roles");
			require(fe::ROM_Manager::find_trailing_free_cpu_addr(rom,9,0xff,16)==body+3187+16 && body+3187<0xa000,
				"hud pushed later bank 9 placements up");
		}
		{
			auto full{source}; for(std::size_t i{0};i<0x2000;++i) full[off(9,0x8000)+i]=0;
			full[off(9,0x8000)]=0xff; refused(full,"AtlasDevEnemyHud");
		}
		for(const auto& region : {"randum","en-transl","512"}) refused(source,"AtlasDevEnemyHud",ORG,0xffe0,region);
		for(const std::string region : {"us-rev-a","eu","jp"}) {
			for(const auto& spec : {"AtlasDevEnemyHud", "AtlasDevEnemyHud names=false",
				"AtlasDevEnemyHud visibility=always", "AtlasDevEnemyHud names=false visibility=always"}) {
				auto rom{regional(region)};require(install(rom,spec,0xfdb2,0xffe0,region)==95,"regional allocation");
			}
		}
		// an expanded rom gets in banks 0 to 15 what the unexpanded one gets
		for(const std::string region : {"us","us-rev-a","eu","jp"}) {
			auto plain{regional(region)}; install(plain,"AtlasDevEnemyHud",ORG,0xffe0,region);
			auto rom{expanded(regional(region))};
			require(install(rom,"AtlasDevEnemyHud",ORG,0xffe0,region+"-512")==95,"expanded allocation");
			plain[4]=0x20;
			require(std::equal(plain.begin(),plain.end(),rom.begin()),"expanded install differs in banks 0 to 15: "+region);
			require(std::all_of(rom.begin()+plain.size(),rom.end(),[](byte b){return b==0xff;}),
				"expanded install wrote above bank 15: "+region);
			auto sixteen{expanded(regional(region))}; sixteen[4]=16;
			refused(sixteen,"AtlasDevEnemyHud",ORG,0xffe0,region+"-512");
		}
		for(auto at : {off(14,0x8897),off(14,0x8203),off(15,0xc134),off(15,0xc238),
			off(15,0xdb6e),off(15,0xf845),off(15,0xf859),off(15,0xe016),
			off(15,0xc235),off(15,ORG)}) {
			auto rom{source}; rom[at]^=1; refused(rom,"AtlasDevEnemyHud");
		}
		refused(source,"AtlasDevEnemyHud",ORG,ORG+94);
		refused(source,"AtlasDevEnemyHud",0xffd0);
		auto short_rom{source}; short_rom.resize(100); refused(short_rom,"AtlasDevEnemyHud");
		for(int at : {0,4,5,6,7}) {auto rom{source};rom[at]=255;refused(rom,"AtlasDevEnemyHud");}
		auto rom{source}; require(install(rom,"AtlasDevEnemyHud mode=vanilla")==0 && rom==source,"vanilla mode writes");
		std::cout<<"enemy HUD variants, relocation, ownership and refusal checks passed\n";
		return 0;
	} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
