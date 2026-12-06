#include "common/klib/Asm6502.h"
#include "fe/Config.h"
#include "fe/ROM_Manager.h"
#include "fh/GeneralHack.h"
#include "fh/HackManager.h"

#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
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
}

int main() {
	try {
		const auto source{fixture()};
		for(bool names : {false,true}) for(bool persistent : {false,true}) {
			const std::string spec{std::string{"AtlasDevEnemyHud names="}+(names?"true":"false")+
				" visibility="+(persistent?"always":"timed")};
			for(word org : {ORG,word{0xfd40}}) {
				auto rom{source}; require(install(rom,spec,org)==95,"fixed allocation changed");
				const std::size_t size{static_cast<std::size_t>((names?3187:1577)-(persistent?5:0))};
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
			auto regional{source};
			if(region=="jp") {
				put(regional,15,0xf90d,{0x9d,0,5,0xe8,0x60});
				put(regional,15,0xf921,{0x85,0xde,0x86,0xdf,0x84,0xe0,0x68,0x85,0xec});
			} else put(regional,15,0xf859,{0x85,0xe2,0x86,0xe3,0x84,0xe4,0x68,0x85,0xec});
			for(const auto& spec : {"AtlasDevEnemyHud", "AtlasDevEnemyHud names=false",
				"AtlasDevEnemyHud visibility=always", "AtlasDevEnemyHud names=false visibility=always"}) {
				auto rom{regional};require(install(rom,spec,0xfdb2,0xffe0,region)==95,"regional allocation");
			}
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
