//
// Created by mctrivia on 14/06/23.
//

#ifndef DIGIASSET_CORE_DIGIASSETRULES_H
#define DIGIASSET_CORE_DIGIASSETRULES_H


#include "BitIO.h"
#include "DigiAssetTypes.h"
#include "DigiByteCore_Types.h"
#include <jsonrpccpp/server.h>

class DigiAssetRules {
    bool _noRules = true;
    bool _rewritable = false;
    bool _movable = true;
    uint64_t _signersRequired = 0;
    std::vector<Signer> _signers;
    ExchangeRate _exchangeRate;
    std::vector<Royalty> _royalties;
    std::vector<std::string> _countryList;
    bool _countryListIsBan = false; //false+_countryList.empty()=kyc not required
    //true+_countryList.empty()=kyc required from any country
    //!_countryList.empty()=kyc required limited countries allowed
    uint64_t _expiry = EXPIRE_NEVER; //584 million years from now = never
    std::vector<VoteOption> _voteOptions;
    uint64_t _deflate = 0;

    std::string _voteLabelsCID; //empty if labels have been processed already

    void decodeApproval(const getrawtransaction_t& txData, BitIO& dataStream);
    void decodeRoyaltyUnits(const getrawtransaction_t& txData, BitIO& dataStream);
    void decodeRoyalties(const getrawtransaction_t& txData, BitIO& dataStream);
    void decodeGeofence(const getrawtransaction_t& txData, BitIO& dataStream);
    void decodeVoteAndExpiry(const getrawtransaction_t& txData, BitIO& dataStream, const std::string& cid);
    void decodeDeflation(const getrawtransaction_t& txData, BitIO& dataStream);

    bool usesStandardVoteAddresses() const;
    unsigned char standardExchangeRateIndex() const;

    friend void serialize(std::vector<uint8_t>& serializedData, const DigiAssetRules& input);
    friend void deserialize(const std::vector<uint8_t>& serializedData, size_t& i, DigiAssetRules& output);

public:
    static const unsigned char RULE_APPROVAL = 0;
    static const unsigned char RULE_ROYALTIES = 1;
    static const unsigned char RULE_GEOFENCE_ALLOWED = 2;
    static const unsigned char RULE_GEOFENCE_DENIED = 3;
    static const unsigned char RULE_VOTE = 4;
    static const unsigned char RULE_EXPIRES = 4; //vote length=0 cutoff!=0
    static const unsigned char RULE_DEFLATION = 5;
    static const unsigned char RULE_ROYALTY_UNITS = 9;

    static const unsigned char RULE_END = 15;

    static const uint64_t MIN_EPOCH_VALUE = 1577836800000; //expiry bellow this are block height above time in ms
    static const uint64_t EXPIRE_NEVER = std::numeric_limits<uint64_t>::max();


    DigiAssetRules() = default;
    DigiAssetRules(const getrawtransaction_t& txData, BitIO& dataStream, const std::string& cid,
                   unsigned char opCode);

    void lock();
    bool isRewritable() const;
    bool empty() const;

    uint64_t getExpiry() const;
    bool isExpiryHeight() const;
    bool expires() const;

    //getters
    uint64_t getRequiredSignerWeight() const; //0 if none required
    std::vector<Signer> getSigners() const;
    bool getIfRequiresRoyalty() const;
    ExchangeRate getRoyaltyCurrency() const;
    std::vector<Royalty> getRoyalties() const;
    bool getIfGeoFenced() const;
    bool getIfCountryAllowedToReceive(const std::string& country) const;
    bool getIfExpired(unsigned int height, uint64_t time) const; //time in seconds since epoch
    bool getIfVote() const;
    bool getIfVoteRestricted() const; //returns true if only allowed to send to vote addresses
    std::vector<VoteOption> getVoteOptions();
    bool getIfValidVoteAddress(const std::string& address) const;
    uint64_t getRequiredBurn() const;

    //setters
    void setRewritable(bool state = true);
    void setRequireSigners(uint64_t requiredWeight, const std::vector<Signer>& signers);
    void setRequireKYC(); //sets so can be sent to any KYCd address
    void setDoesNotRequireKYC();
    void setRequireKYC(const std::vector<std::string>& countries,
                       bool banList = false); //sets countries allowed to hold(optionally countries not allowed)
    void setRoyalties(const std::vector<Royalty>& royalties, const ExchangeRate& rate = {});
    void setVote(const std::vector<VoteOption>& voteOptions, uint64_t expiry = EXPIRE_NEVER,
                 bool movable = true); //movable=false means asset may ONLY be sent to vote addresses
    void setExpiry(uint64_t expiry);
    void setDeflationary(uint64_t deflateRate);

    //encoding(inverse of the chain decode constructor above)
    struct RuleOutput {
        std::string address;
        uint64_t sats;
    };
    //outputs the issuance transaction must include for these rules to be encodable.  Add them
    //to the transaction contiguously and pass the vout index of the first one to encode()
    std::vector<RuleOutput> getRequiredOutputs() const;
    //appends the rules bitstream(rule nibbles, end marker, 1-padding to byte boundary).
    //firstRuleOutput = vout index of the first output from getRequiredOutputs()
    void encode(BitIO& stream, unsigned int firstRuleOutput) const;

    //comparators
    bool operator==(const DigiAssetRules& b) const; //needed for testing class


    Json::Value toJSON();

    /*
   ███████╗██████╗ ██████╗  ██████╗ ██████╗ ███████╗
   ██╔════╝██╔══██╗██╔══██╗██╔═══██╗██╔══██╗██╔════╝
   █████╗  ██████╔╝██████╔╝██║   ██║██████╔╝███████╗
   ██╔══╝  ██╔══██╗██╔══██╗██║   ██║██╔══██╗╚════██║
   ███████╗██║  ██║██║  ██║╚██████╔╝██║  ██║███████║
   ╚══════╝╚═╝  ╚═╝╚═╝  ╚═╝ ╚═════╝ ╚═╝  ╚═╝╚══════╝
    */
    class exception : public std::exception {
    protected:
        std::string _lastErrorMessage;
        mutable std::string _fullErrorMessage;

    public:
        explicit exception(const std::string& message = "Unknown") : _lastErrorMessage(message) {}

        virtual const char* what() const noexcept override {
            _fullErrorMessage = "DigiAsset Rules Exception: " + _lastErrorMessage;
            return _fullErrorMessage.c_str();
        }
    };

    class exceptionInvalidRule : public exception {
    public:
        explicit exceptionInvalidRule()
            : exception("Invalid Rule defined") {}
    };

    class exceptionVoteOptionsCorrupt : public exception {
    public:
        explicit exceptionVoteOptionsCorrupt()
            : exception("Vote option meta data is corrupt or missing") {}
    };
};


#endif //DIGIASSET_CORE_DIGIASSETRULES_H
