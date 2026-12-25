/**
 * @file Relaunch.cpp
 * @brief A standalone instrument that starts itself again (see Relaunch.h).
 * @author Rene Weller
 */
#include "Relaunch.h"
#include "Frame.h"

#include <thread>

namespace frame
{

namespace
{
/**
 * @brief The lock a process holds while it lives, so that the next one can wait for its end.
 * @param[in] app  the instrument's name
 * @return the lock
 */
juce::InterProcessLock &alive( const juce::String &app )
{
    static juce::InterProcessLock lock( app + " relaunch" );
    return lock;
}
}   // namespace

juce::File Relaunch::note( const juce::String &app )
{
    return juce::File::getSpecialLocation( juce::File::userApplicationDataDirectory )
        .getChildFile( app )
        .getChildFile( "relaunch.xml" );
}

bool Relaunch::allowed( const juce::String &app )
{
    if ( !juce::JUCEApplicationBase::isStandaloneApp() || juce::JUCEApplicationBase::getInstance() == nullptr ) return false;
    juce::StringArray  times = juce::StringArray::fromTokens( Settings::of( app ).value( "relaunches", "" ), " ", "" );
    const juce::int64  now = juce::Time::currentTimeMillis();
    int                recent = 0;
    for ( const juce::String &t : times )
        if ( now - t.getLargeIntValue() < 3600 * 1000 ) ++recent;
    return recent < MostPerHour;
}

bool Relaunch::go( const juce::String &app, const Relaunch &what )
{
    juce::XmlElement x( "RELAUNCH" );
    x.setAttribute( "time", juce::String( juce::Time::currentTimeMillis() ) );
    x.setAttribute( "state", what.m_state.toBase64Encoding() );
    x.setAttribute( "journey", what.m_journey );
    x.setAttribute( "step", what.m_step );
    x.setAttribute( "desk", what.m_desk );
    const juce::File f = note( app );
    f.getParentDirectory().createDirectory();
    if ( !x.writeTo( f ) ) return false;
    alive( app ).enter( 0 );
    if ( !juce::File::getSpecialLocation( juce::File::currentExecutableFile ).startAsProcess() )
    {
        f.deleteFile();
        alive( app ).exit();
        return false;
    }
    Settings          &s = Settings::of( app );
    juce::StringArray  times = juce::StringArray::fromTokens( s.value( "relaunches", "" ), " ", "" );
    times.add( juce::String( juce::Time::currentTimeMillis() ) );
    while ( times.size() > MostPerHour ) times.remove( 0 );
    s.setValue( "relaunches", times.joinIntoString( " " ) );
    std::thread(
        []
        {
            std::this_thread::sleep_for( std::chrono::seconds( 10 ) );
            juce::Process::terminate();
        } )
        .detach();
    juce::JUCEApplicationBase::quit();
    return true;
}

bool Relaunch::take( const juce::String &app, Relaunch &what )
{
    const juce::File f = note( app );
    if ( !f.existsAsFile() ) return false;
    const auto x = juce::XmlDocument::parse( f );
    f.deleteFile();
    if ( x == nullptr || juce::Time::currentTimeMillis() - x->getStringAttribute( "time" ).getLargeIntValue() > 120 * 1000 )
        return false;
    if ( alive( app ).enter( 20000 ) ) alive( app ).exit();
    what.m_state.fromBase64Encoding( x->getStringAttribute( "state" ) );
    what.m_journey = x->getStringAttribute( "journey" );
    what.m_step = x->getIntAttribute( "step" );
    what.m_desk = x->getStringAttribute( "desk" );
    return true;
}

}   // namespace frame
